// The GLFW/Vulkan headers below reach <windows.h>, whose min/max macros would
// otherwise shadow the std::min/std::max templates and Jolt's Vec3/Quat
// inRandom.min()/inRandom.max() calls.
#define NOMINMAX
#define IMGUI_DEFINE_MATH_OPERATORS

#include "EditorApplication.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>

#include <Foundry/Assets/AssetLibrary.h>
#include <Foundry/Assets/Prefab.h>
#include <Foundry/Audio/AudioDevice.h>
#include <Foundry/Audio/Sound.h>
#include <Foundry/Core/Base.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Core/ProjectExporter.h>
#include <Foundry/Core/UUID.h>
#include <Foundry/Physics/PhysicsWorld.h>
#include <Foundry/Platform/Input.h>
#include <Foundry/Platform/KeyCodes.h>
#include <Foundry/Platform/Window.h>
#include <Foundry/Renderer/Device.h>
#include <Foundry/Renderer/Mesh.h>
#include <Foundry/Renderer/ModelLoader.h>
#include <Foundry/Renderer/Renderer.h>
#include <Foundry/Scene/AudioSourceComponent.h>
#include <Foundry/Scene/CameraComponent.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/MeshRendererComponent.h>
#include <Foundry/Scene/RigidBodyComponent.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>
#include <Foundry/Scripting/ScriptBindings.h>
#include <Foundry/Scripting/ScriptComponent.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace FoundryEditor
{
	using namespace Foundry;

	// Scene::EntityInfo is nested; the hierarchy and content panels
	// enumerate it constantly, so the short name is imported once here.
	using EntityInfo = Scene::EntityInfo;

	namespace
	{
		// Process-start reference for the startup attribution timers. Matches
		// FoundryRuntime's, so both executables report their phases identically
		// and a slow startup can be bisected without re-instrumenting.
		const std::chrono::steady_clock::time_point c_ProcessStart = std::chrono::steady_clock::now();

		double ElapsedMs()
		{
			return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c_ProcessStart).count();
		}

		// ---------------------------------------------------------------------
		// Shared editor lighting.
		//
		// The editor is a tool, not a game: one sun plus an ambient floor, fixed
		// for the life of the process, so every scene is lit identically and a
		// screenshot from one session matches the next.
		// ---------------------------------------------------------------------
		constexpr glm::vec3 c_LightDirection{-0.35f, -1.0f, -0.25f};
		constexpr float c_LightIntensity = 1.6f;
		constexpr glm::vec4 c_LightColor{1.0f, 0.96f, 0.9f, 1.0f};

		constexpr float c_GridSize = 40.0f;
		constexpr float c_GizmoSnapTranslation = 0.25f;
		constexpr float c_GizmoSnapRotation = 5.0f;
		constexpr float c_GizmoSnapScale = 0.25f;

		// The overlay command buffers are indexed by frame parity, so the array
		// in the header is sized for exactly two.
		constexpr size_t c_OverlayBufferCount = 2;

		void CheckVk(VkResult result, const char* context)
		{
			if (result != VK_SUCCESS)
				FZ_LOG_ERROR("Vulkan call '{}' failed with result {}", context, static_cast<int>(result));
		}

		const char* ShapeTypeName(const RigidBodyComponent::ShapeType shapeType)
		{
			switch (shapeType)
			{
				case RigidBodyComponent::ShapeType::Sphere:
					return "Sphere";
				case RigidBodyComponent::ShapeType::Capsule:
					return "Capsule";
				default:
					return "Box";
			}
		}

		const char* MotionTypeName(const JPH::EMotionType motionType)
		{
			switch (motionType)
			{
				case JPH::EMotionType::Static:
					return "Static";
				case JPH::EMotionType::Kinematic:
					return "Kinematic";
				default:
					return "Dynamic";
			}
		}

		std::string ToLower(std::string value)
		{
			std::transform(value.begin(), value.end(), value.begin(),
			               [](const unsigned char character)
			               {
				               return static_cast<char>(std::tolower(character));
			               });
			return value;
		}

		bool IsModelFile(const std::filesystem::path& path)
		{
			const std::string extension = ToLower(path.extension().string());
			return extension == ".glb" || extension == ".gltf";
		}

		bool IsScriptFile(const std::filesystem::path& path)
		{
			return ToLower(path.extension().string()) == ".lua";
		}

		bool IsAudioFile(const std::filesystem::path& path)
		{
			const std::string extension = ToLower(path.extension().string());
			return extension == ".wav" || extension == ".ogg" || extension == ".flac";
		}

		bool IsTextureFile(const std::filesystem::path& path)
		{
			const std::string extension = ToLower(path.extension().string());
			return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".tga";
		}

		// A path the editor can hand to FileSystem::Resolve: relative to the
		// project root so both the panels and the automation API agree.
		std::filesystem::path RelativeToProject(const std::filesystem::path& path)
		{
			const std::filesystem::path projectPath = FileSystem::GetProjectPath();
			if (projectPath.empty())
				return path;

			std::error_code error;
			const std::filesystem::path relative = std::filesystem::relative(path, projectPath, error);
			if (error || relative.empty())
				return path;
			return relative;
		}

		bool EntityExists(Scene& scene, const Entity& entity)
		{
			if (!entity.IsValid())
				return false;

			for (const EntityInfo& info : scene.GetEntities())
			{
				if (info.handle == entity.GetHandle())
					return true;
			}
			return false;
		}

		Entity FindEntityByName(Scene& scene, const std::string& name)
		{
			for (const EntityInfo& info : scene.GetEntities())
			{
				if (info.name == name)
					return Entity(scene, info.handle);
			}
			return Entity{};
		}

		// Deserialization rebuilds every handle, so a selection taken before
		// play is re-resolved through the UUID that survived the round trip.
		Entity FindEntityByUUID(Scene& scene, const Foundry::UUID& uuid)
		{
			for (const EntityInfo& info : scene.GetEntities())
			{
				if (info.uuid == uuid)
					return Entity(scene, info.handle);
			}
			return Entity{};
		}

		ImGuizmo::OPERATION ToImGuizmoOperation(const GizmoOperation operation)
		{
			switch (operation)
			{
				case GizmoOperation::Rotate:
					return ImGuizmo::ROTATE;
				case GizmoOperation::Scale:
					return ImGuizmo::SCALE;
				default:
					return ImGuizmo::TRANSLATE;
			}
		}

		ImGuizmo::MODE ToImGuizmoMode(const GizmoSpace space)
		{
			return space == GizmoSpace::Local ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
		}

		RigidBodyComponent::ShapeType ToShapeType(const std::string& shape)
		{
			if (shape == "Sphere")
				return RigidBodyComponent::ShapeType::Sphere;
			if (shape == "Capsule")
				return RigidBodyComponent::ShapeType::Capsule;
			return RigidBodyComponent::ShapeType::Box;
		}

		// A quaternion written out as four drag floats reads better in the
		// inspector than three raw axis values.
		glm::quat NormalizeRotation(const glm::quat& rotation)
		{
			const glm::quat normalized = glm::normalize(rotation);
			return glm::length(normalized) > 0.5f ? normalized : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		}
	}

	// ---------------------------------------------------------------------------
	// Construction
	// ---------------------------------------------------------------------------

	EditorApplication::EditorApplication(const Specification& specification)
	    : Application(specification)
	    , m_Device(std::make_unique<Device>(GetWindow()))
	    , m_Renderer(std::make_unique<Renderer>(*m_Device))
	    , m_Scene(std::make_unique<Scene>())
	    , m_EditorCamera(std::make_unique<EditorCamera>())
	{
		FZ_LOG_INFO("startup: Device/Renderer/Scene constructed in {:.0f} ms", ElapsedMs());

		// Assets resolve against the repository root, which is the project path
		// the tests use as well; the editor binary lives three levels below it.
		if (FileSystem::GetProjectPath().empty())
			FileSystem::SetProjectPath(std::filesystem::current_path());

		m_Scene->GetAudioDevice().Initialise();
		FZ_LOG_INFO("startup: audio initialised at {:.0f} ms", ElapsedMs());

		m_Renderer->SetDirectionalLight(c_LightDirection, c_LightIntensity, c_LightColor);

		// The environment map is optional: a missing HDRI leaves the IBL
		// contribution at zero rather than failing startup.
		const std::filesystem::path environment = FileSystem::Resolve("assets/hdris/qwantani_puresky_1k.hdr");
		if (!m_Renderer->LoadEnvironment(environment))
			FZ_LOG_WARN("Environment map '{}' not found; lighting falls back to the directional light", environment.string());
		FZ_LOG_INFO("startup: environment loaded at {:.0f} ms", ElapsedMs());

		RefreshContentDirectory();
		InitOverlay();
		RegisterAutomationBindings();
		FZ_LOG_INFO("startup: overlay and automation ready at {:.0f} ms", ElapsedMs());

		FZ_LOG_INFO("Foundry editor ready");
	}

	EditorApplication::~EditorApplication()
	{
		ShutdownOverlay();
		m_Scene->GetAudioDevice().Shutdown();
	}

	// ---------------------------------------------------------------------------
	// Frame
	// ---------------------------------------------------------------------------

	void EditorApplication::OnUpdate(const Timestep& timestep)
	{
		// Exponential moving average: stable readout without a second window
		// of state, and m_FrameCount stays monotonic for the panel.
		++m_FrameCount;
		const float frameTime = timestep.m_Time;
		if (frameTime > 0.0f)
		{
			const float instantaneous = 1.0f / frameTime;
			m_FPS = m_FPS > 0.0f ? m_FPS * 0.9f + instantaneous * 0.1f : instantaneous;
		}

		PollWindow();

		UpdateViewportCamera(timestep);

		const uint32_t imageIndex = m_Device->BeginFrame();

		RenderScene(timestep, imageIndex);

		ImGui_ImplGlfw_NewFrame();
		ImGui_ImplVulkan_NewFrame();
		ImGui::NewFrame();

		// The dockspace host spans the whole viewport, so the panels are
		// children of it and the 3D scene shows through the empty centre.
		DrawEditorDockspace();

		ImGui::Render();

		RenderOverlay(imageIndex);

		m_OverlayFrameIndex = (m_OverlayFrameIndex + 1) % c_OverlayBufferCount;

		// Device::EndFrame signals the present semaphore, presents the acquired
		// image and closes this frame's fence. No other layer calls it, so the
		// editor owns the tail of the frame protocol.
		m_Device->EndFrame(imageIndex);
	}

	void EditorApplication::PollWindow()
	{
		GLFWwindow* const window = GetWindow().GetHandle();

		if (glfwWindowShouldClose(window))
			m_Running = false;

		int framebufferWidth = 0;
		int framebufferHeight = 0;
		glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
		HandleFramebufferResize(framebufferWidth, framebufferHeight);
	}

	void EditorApplication::HandleFramebufferResize(const int width, const int height)
	{
		if (width == m_LastFramebufferWidth && height == m_LastFramebufferHeight)
			return;

		m_LastFramebufferWidth = width;
		m_LastFramebufferHeight = height;

		if (width <= 0 || height <= 0)
			return;

		m_EditorCamera->SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));

		// The swapchain is rebuilt at the engine layer; every Vulkan object the
		// overlay owns that referred to an old swapchain image is now stale.
		m_Device->OnResize();

		DestroyOverlayResources();
		CreateOverlayResources();

		ImGui_ImplVulkan_SetMinImageCount(m_Device->GetBackbufferImageCount());
	}

	// ---------------------------------------------------------------------------
	// Playback
	// ---------------------------------------------------------------------------

	void EditorApplication::Play()
	{
		if (m_Playing)
			return;

		m_PlaybackSnapshot = m_Scene->Serialize();
		m_Playing = true;
	}

	void EditorApplication::Stop()
	{
		if (!m_Playing)
			return;

		// Deserialization clears the scene and rebuilds it from the snapshot,
		// so the simulation's drift never reaches the edited scene. Handles are
		// rebuilt too, so the UUID is captured first and the selection
		// re-resolved afterwards.
		const Entity previousSelection = m_SelectedEntity;
		Foundry::UUID selectedUUID;
		for (const EntityInfo& info : m_Scene->GetEntities())
		{
			if (info.handle == previousSelection.GetHandle())
			{
				selectedUUID = info.uuid;
				break;
			}
		}

		m_Scene->Deserialize(m_PlaybackSnapshot);
		m_PlaybackSnapshot = nlohmann::json();
		m_Playing = false;

		m_SelectedEntity = FindEntityByUUID(*m_Scene, selectedUUID);
	}

	void EditorApplication::UpdatePlayback(const Timestep& timestep)
	{
		m_Scene->Update(timestep);

		// Sound is spatialized against the editor camera, so walking the
		// viewport hears the scene the way a player would.
		AudioDevice& audio = m_Scene->GetAudioDevice();
		audio.SetListenerPosition(m_EditorCamera->GetPosition());
		audio.SetListenerDirection(m_EditorCamera->GetForward(), m_EditorCamera->GetUp());
	}

	void EditorApplication::UpdateViewportCamera(const Timestep& timestep)
	{
		EditorCamera::Input input;
		input.MouseDelta = Input::GetMouseDelta();
		input.MoveDirection = {0.0f, 0.0f, 0.0f};

		const bool captureMouse = ImGui::GetIO().WantCaptureMouse;

		if (!captureMouse)
		{
			if (Input::IsKeyDown(GLFW_KEY_W))
				input.MoveDirection.z -= 1.0f;
			if (Input::IsKeyDown(GLFW_KEY_S))
				input.MoveDirection.z += 1.0f;
			if (Input::IsKeyDown(GLFW_KEY_A))
				input.MoveDirection.x -= 1.0f;
			if (Input::IsKeyDown(GLFW_KEY_D))
				input.MoveDirection.x += 1.0f;
			if (Input::IsKeyDown(GLFW_KEY_LEFT_CONTROL))
				input.MoveDirection.y -= 1.0f;
			if (Input::IsKeyDown(GLFW_KEY_SPACE))
				input.MoveDirection.y += 1.0f;

			input.Orbit = Input::IsMouseDown(GLFW_MOUSE_BUTTON_RIGHT);
			input.Pan = Input::IsMouseDown(GLFW_MOUSE_BUTTON_MIDDLE);
			input.Fly = Input::IsKeyDown(GLFW_KEY_LEFT_SHIFT);

			input.ScrollOffset = Input::GetScrollOffset().y;
		}

		input.DeltaTime = timestep.m_Time;

		m_EditorCamera->OnUpdate(input);

		// Gizmo shortcuts. The numbers never collide with the camera keys.
		if (!captureMouse)
		{
			if (Input::IsKeyPressed(GLFW_KEY_1))
				SetGizmoOperation(GizmoOperation::Translate);
			if (Input::IsKeyPressed(GLFW_KEY_2))
				SetGizmoOperation(GizmoOperation::Rotate);
			if (Input::IsKeyPressed(GLFW_KEY_3))
				SetGizmoOperation(GizmoOperation::Scale);
			if (Input::IsKeyPressed(GLFW_KEY_G))
				SetGridVisible(!m_ShowGrid);
		}
	}

	// ---------------------------------------------------------------------------
	// Selection
	// ---------------------------------------------------------------------------

	void EditorApplication::SelectEntity(const Entity& entity)
	{
		m_SelectedEntity = entity;
	}

	// ---------------------------------------------------------------------------
	// Project
	// ---------------------------------------------------------------------------

	void EditorApplication::NewProject()
	{
		m_Scene->Deserialize(nlohmann::json());
		m_ProjectPath.clear();
		m_ContentDirectories.clear();
		m_SelectedEntity = Entity{};
		m_Playing = false;
		m_PlaybackSnapshot = nlohmann::json();

		RefreshContentDirectory();
		FZ_LOG_INFO("New project");
	}

	bool EditorApplication::OpenProject(const std::string& path)
	{
		std::filesystem::path projectFile(path);

		// A directory is shorthand for the manifest inside it, so the editor
		// and the runtime accept the same --project argument. Without this a
		// directory passes exists() and then fails to open as a file, which
		// reports "could not open" for a path that is plainly there.
		if (std::filesystem::is_directory(projectFile))
			projectFile /= "project.json";

		if (!std::filesystem::exists(projectFile))
		{
			FZ_LOG_ERROR("OpenProject: '{}' does not exist", path);
			return false;
		}

		std::ifstream file(projectFile);
		if (!file.is_open())
		{
			FZ_LOG_ERROR("OpenProject: could not open '{}'", path);
			return false;
		}

		nlohmann::json manifest;
		try
		{
			file >> manifest;
		}
		catch (const nlohmann::json::exception& exception)
		{
			FZ_LOG_ERROR("OpenProject: '{}' is not valid JSON: {}", projectFile.string(), exception.what());
			return false;
		}

		m_ProjectPath = std::filesystem::weakly_canonical(projectFile).string();

		const std::filesystem::path projectDirectory = std::filesystem::path(m_ProjectPath).parent_path();
		FileSystem::SetProjectPath(projectDirectory);

		// assetPaths are relative to the directory holding project.json, so
		// "../../assets" in projects/test/project.json resolves to assets/.
		m_ContentDirectories.clear();
		if (manifest.contains("assetPaths") && manifest["assetPaths"].is_array())
		{
			for (const nlohmann::json& entry : manifest["assetPaths"])
			{
				if (!entry.is_string())
					continue;

				const std::filesystem::path directory =
				    std::filesystem::weakly_canonical(projectDirectory / entry.get<std::string>());
				m_ContentDirectories.push_back(directory.string());
			}
		}

		if (m_ContentDirectories.empty())
			m_ContentDirectories.push_back(std::filesystem::weakly_canonical(projectDirectory / "assets").string());

		// The scene manifest points at the scene file; a missing one simply
		// starts an empty scene rather than failing the open.
		const std::string scenePath = manifest.value("scene", std::string{});
		if (!scenePath.empty())
		{
			const std::filesystem::path resolvedScene = std::filesystem::weakly_canonical(projectDirectory / scenePath);
			if (std::filesystem::exists(resolvedScene))
				m_Scene->LoadFromFile(resolvedScene);
			else
				FZ_LOG_WARN("OpenProject: scene '{}' not found", resolvedScene.string());
		}
		else
		{
			m_Scene->Deserialize(nlohmann::json());
		}

		RefreshContentDirectory();
		FZ_LOG_INFO("Opened project '{}'", m_ProjectPath);
		return true;
	}

	bool EditorApplication::SaveProject()
	{
		if (m_ProjectPath.empty())
			return false;
		return SaveProjectAs(m_ProjectPath);
	}

	bool EditorApplication::SaveProjectAs(const std::string& path)
	{
		const std::filesystem::path projectFile(path);
		const std::filesystem::path projectDirectory = projectFile.parent_path();

		std::error_code error;
		std::filesystem::create_directories(projectDirectory, error);

		nlohmann::json manifest;
		manifest["name"] = projectFile.stem().string();
		manifest["version"] = 1;
		manifest["scene"] = "scene.fscene.json";

		nlohmann::json assetPaths = nlohmann::json::array();
		for (const std::string& directory : m_ContentDirectories)
			assetPaths.push_back(std::filesystem::relative(directory, projectDirectory, error).generic_string());
		manifest["assetPaths"] = assetPaths;

		nlohmann::json settings = nlohmann::json::object();
		settings["startScript"] = std::string{};
		manifest["settings"] = settings;

		std::ofstream file(projectFile);
		if (!file.is_open())
		{
			FZ_LOG_ERROR("SaveProjectAs: could not write '{}'", projectFile.string());
			return false;
		}
		file << manifest.dump(2) << '\n';
		file.close();

		m_ProjectPath = std::filesystem::weakly_canonical(projectFile).string();

		const std::filesystem::path sceneFile = projectDirectory / "scene.fscene.json";
		m_Scene->SaveToFile(sceneFile);

		FZ_LOG_INFO("Saved project '{}'", m_ProjectPath);
		return true;
	}

	bool EditorApplication::ExportProject(const std::string& outputDirectory)
	{
		if (m_ProjectPath.empty())
		{
			FZ_LOG_ERROR("ExportProject: no project is open");
			return false;
		}

		if (outputDirectory.empty())
		{
			FZ_LOG_ERROR("ExportProject: no output directory was supplied");
			return false;
		}

		// The runtime is the sibling of this executable: every preset places
		// both in bin/, so the editor finds it rather than being told where to
		// look. A missing runtime degrades to a content-only export instead of
		// failing, because the content is still worth shipping.
		std::filesystem::path runtimeExecutable;
		const std::filesystem::path executableDirectory = FileSystem::GetExecutableDirectory();
		if (!executableDirectory.empty())
		{
#if defined(_WIN32)
			const std::filesystem::path candidate = executableDirectory / "FoundryRuntime.exe";
#else
			const std::filesystem::path candidate = executableDirectory / "FoundryRuntime";
#endif
			if (std::filesystem::is_regular_file(candidate))
				runtimeExecutable = candidate;
			else
				FZ_LOG_WARN("ExportProject: '{}' not found — exporting content only", candidate.string());
		}

		ExportSpecification specification;
		specification.m_ProjectFile = m_ProjectPath;
		specification.m_OutputDirectory = outputDirectory;
		specification.m_ContentDirectories.reserve(m_ContentDirectories.size());
		for (const std::string& directory : m_ContentDirectories)
			specification.m_ContentDirectories.push_back(std::filesystem::path(directory));
		specification.m_RuntimeExecutable = runtimeExecutable;

		const ExportResult result = ProjectExporter::Export(specification);
		if (!result.m_Success)
		{
			FZ_LOG_ERROR("ExportProject: {}", result.m_Error);
			return false;
		}

		FZ_LOG_INFO("Exported project to '{}' ({} files). Launch with: FoundryRuntime --project \"{}\"",
		            std::filesystem::weakly_canonical(outputDirectory).string(), result.m_FileCount,
		            result.m_ProjectFile.string());

		return true;
	}

	// ---------------------------------------------------------------------------
	// Scene editing
	//
	// Every mutation the panels perform lives here, so a script driving the
	// automation API takes exactly the same code path as a mouse click.
	// ---------------------------------------------------------------------------

	Entity EditorApplication::CreateEntity(const std::string& name)
	{
		Entity entity = m_Scene->CreateEntity(name.empty() ? "Entity" : name);

		// Scene::CreateEntity deliberately adds no components; an entity with
		// no transform is invisible to the viewport, so give it one.
		entity.AddComponent<TransformComponent>();

		SelectEntity(entity);
		return entity;
	}

	void EditorApplication::DestroyEntity(const Entity& entity)
	{
		if (!EntityExists(*m_Scene, entity))
			return;

		m_Scene->DestroyEntity(entity);

		if (m_SelectedEntity == entity)
			m_SelectedEntity = Entity{};
	}

	void EditorApplication::RenameEntity(const Entity& entity, const std::string& name)
	{
		if (!EntityExists(*m_Scene, entity))
			return;

		m_Scene->SetEntityName(entity.GetHandle(), name);
	}

	void EditorApplication::SetEntityPosition(const Entity& entity, const glm::vec3& position)
	{
		TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
		if (transform == nullptr)
			return;

		transform->SetPosition(position);
	}

	void EditorApplication::SetEntityRotation(const Entity& entity, const glm::quat& rotation)
	{
		TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
		if (transform == nullptr)
			return;

		transform->SetRotation(NormalizeRotation(rotation));
	}

	void EditorApplication::SetEntityScale(const Entity& entity, const glm::vec3& scale)
	{
		TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
		if (transform == nullptr)
			return;

		transform->SetScale(scale);
	}

	void EditorApplication::AddMeshRenderer(const Entity& entity, const std::string& meshPath)
	{
		MeshRendererComponent* const existing = entity.TryGetComponent<MeshRendererComponent>();
		if (existing != nullptr)
		{
			existing->SetMeshAssetPath(meshPath);
			return;
		}

		glTFModel* const model = LoadModel(meshPath);
		if (model == nullptr || model->Meshes.empty())
		{
			FZ_LOG_WARN("AddMeshRenderer: '{}' loaded no meshes", meshPath);
			return;
		}

		MeshRendererComponent& renderer = entity.AddComponent<MeshRendererComponent>();
		renderer.SetMesh(std::move(model->Meshes.front()));

		// The model stays alive in m_ModelKeepAlive: MeshDrawCommand borrows
		// mesh and texture pointers out of it for the length of a frame.
		const glTFMaterial& material = *model->Materials.front();
		renderer.SetAlbedoFactor(material.AlbedoFactor);
		renderer.SetMetallicFactor(material.MetallicFactor);
		renderer.SetRoughnessFactor(material.RoughnessFactor);
		renderer.SetAlbedoTexture(material.AlbedoTexture.get());
		renderer.SetNormalTexture(material.NormalTexture.get());
		renderer.SetMetallicRoughnessTexture(material.MetallicRoughnessTexture.get());
		renderer.SetMeshAssetPath(meshPath);
	}

	void EditorApplication::AddScript(const Entity& entity, const std::string& scriptPath)
	{
		if (entity.TryGetComponent<ScriptComponent>() != nullptr)
			return;

		// ScriptComponent's constructor loads the script; there is no public
		// Load() to call afterwards.
		entity.AddComponent<ScriptComponent>(scriptPath);
	}

	// ---------------------------------------------------------------------------
	// Automation
	// ---------------------------------------------------------------------------

	void EditorApplication::RegisterAutomationBindings()
	{
		// ScriptBindings already registers the Entity usertype plus the
		// CreateEntity/DestroyEntity globals. The editor layers its own editing
		// API on top so a Lua script can build the same scene the panels build.
		sol::state* const state = m_Scene->GetScriptBindings().GetState();
		if (state == nullptr)
			return;

		state->set_function("SelectEntity",
		                    [this](const Entity& entity)
		                    {
			                    SelectEntity(entity);
		                    });
		state->set_function("GetEntity",
		                    [this](const std::string& name) -> Entity
		                    {
			                    return FindEntityByName(*m_Scene, name);
		                    });
		state->set_function("GetEntities",
		                    [this]() -> std::vector<Entity>
		                    {
			                    std::vector<Entity> entities;
			                    entities.reserve(m_Scene->GetEntities().size());
			                    for (const EntityInfo& info : m_Scene->GetEntities())
				                    entities.push_back(Entity(*m_Scene, info.handle));
			                    return entities;
		                    });

		state->set_function("RenameEntity",
		                    [this](const Entity& entity, const std::string& name)
		                    {
			                    RenameEntity(entity, name);
		                    });
		state->set_function("SetPosition",
		                    [this](const Entity& entity, float x, float y, float z)
		                    {
			                    SetEntityPosition(entity, glm::vec3(x, y, z));
		                    });
		state->set_function("SetRotation",
		                    [this](const Entity& entity, float x, float y, float z, float w)
		                    {
			                    SetEntityRotation(entity, glm::quat(w, x, y, z));
		                    });
		state->set_function("SetScale",
		                    [this](const Entity& entity, float x, float y, float z)
		                    {
			                    SetEntityScale(entity, glm::vec3(x, y, z));
		                    });

		state->set_function("AddMeshRenderer",
		                    [this](const Entity& entity, const std::string& path)
		                    {
			                    AddMeshRenderer(entity, path);
		                    });

		// Albedo is already a scene property the inspector panels and the
		// scene loader write, so a script needs it too: without it every
		// entity a script creates renders in the default albedo, and a game
		// built purely through the automation API cannot tell its pieces
		// apart.
		state->set_function("SetColor",
		                    [](const Entity& entity, float r, float g, float b, float a)
		                    {
			                    if (auto* renderer = entity.TryGetComponent<MeshRendererComponent>())
			                    {
				                    renderer->SetAlbedoFactor(glm::vec4(r, g, b, a));
			                    }
		                    });

		state->set_function("AddScript",
		                    [this](const Entity& entity, const std::string& path)
		                    {
			                    AddScript(entity, path);
		                    });

		// Prefabs are the one asset kind with a loaded representation, so
		// they are the one asset kind a script can place. Names come back
		// as a table: sol2 hands a std::vector back as userdata, which Lua
		// cannot iterate with ipairs.
		state->set_function("GetPrefabNames",
		                    [this, state]() -> sol::table
		                    {
			                    SyncAssetLibrary();

			                    sol::table names = state->create_table();
			                    std::size_t index = 1;
			                    for (const Prefab& prefab : m_AssetLibrary.ListPrefabs())
			                    {
				                    names[index] = prefab.GetName();
				                    ++index;
			                    }

			                    return names;
		                    });

		state->set_function("InstantiatePrefab",
		                    [this](const std::string& name, float x, float y, float z) -> Entity
		                    {
			                    SyncAssetLibrary();

			                    const Prefab* const prefab = m_AssetLibrary.LoadPrefab(name);
			                    if (prefab == nullptr)
			                    {
				                    FZ_LOG_WARN("InstantiatePrefab: no prefab named '{}'", name);
				                    return Entity{};
			                    }

			                    const std::vector<Entity> created = m_Scene->InstantiatePrefab(*prefab, glm::vec3(x, y, z));
			                    return created.empty() ? Entity{} : created.front();
		                    });

		state->set_function("AddRigidBody",
		                    [this](const Entity& entity, const std::string& shape, float width, float height, float depth)
		                    {
			                    entity.AddComponent<RigidBodyComponent>(ToShapeType(shape), width, height, depth);
		                    });

		state->set_function("AddAudioSource",
		                    [this](const Entity& entity, const std::string& path)
		                    {
			                    entity.AddComponent<AudioSourceComponent>(path);
		                    });

		state->set_function("Play",
		                    [this]
		                    {
			                    Play();
		                    });
		state->set_function("Stop",
		                    [this]
		                    {
			                    Stop();
		                    });
		state->set_function("IsPlaying",
		                    [this]
		                    {
			                    return m_Playing;
		                    });

		state->set_function("OpenProject",
		                    [this](const std::string& path)
		                    {
			                    return OpenProject(path);
		                    });
		state->set_function("SaveProject",
		                    [this]
		                    {
			                    return SaveProject();
		                    });
		state->set_function("ExportProject",
		                    [this](const std::string& outputDirectory)
		                    {
			                    return ExportProject(outputDirectory);
		                    });

		state->set_function("Log",
		                    [this](const std::string& message)
		                    {
			                    FZ_LOG_INFO("{}", message);
		                    });
	}

	void EditorApplication::RunAutomationScript(const std::string& path)
	{
		sol::state* const state = m_Scene->GetScriptBindings().GetState();
		if (state == nullptr)
			return;

		const std::filesystem::path scriptPath = FileSystem::Resolve(path);
		if (!std::filesystem::exists(scriptPath))
		{
			FZ_LOG_ERROR("RunAutomationScript: '{}' not found", path);
		}

		const std::string source = FileSystem::ReadFile(scriptPath);
		if (source.empty())
		{
			FZ_LOG_ERROR("RunAutomationScript: '{}' is empty or unreadable", path);
			return;
		}

		// safe_script never panics; a load or runtime error comes back as an
		// invalid result carrying the message.
		const sol::protected_function_result result =
		    state->safe_script(source, sol::script_pass_on_error, scriptPath.string());
		if (!result.valid())
		{
			const sol::error error = result;
			FZ_LOG_ERROR("Automation script '{}': {}", scriptPath.string(), error.what());
		}
	}

	// ---------------------------------------------------------------------------
	// Helpers
	// ---------------------------------------------------------------------------

	glm::vec3 EditorApplication::GetEntityWorldPosition(const Entity& entity) const
	{
		const TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
		if (transform == nullptr)
			return glm::vec3(0.0f);

		// The hierarchy is flat, so a component's local matrix is its world
		// matrix; column three holds the translation.
		return glm::vec3(transform->GetLocalMatrix()[3]);
	}

	glTFModel* EditorApplication::LoadModel(const std::string& path)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);
		if (!std::filesystem::exists(resolved))
		{
			FZ_LOG_WARN("LoadModel: '{}' not found", path);
			return nullptr;
		}

		std::unique_ptr<glTFModel> model = ModelLoader::Load(m_Device->GetDevice(), "Editor", resolved);
		if (model == nullptr)
			return nullptr;

		// MeshDrawCommand borrows pointers into the model, so every loaded
		// model outlives the frame that referenced it.
		m_ModelKeepAlive.push_back(std::move(model));
		return m_ModelKeepAlive.back().get();
	}

	void EditorApplication::RefreshContentDirectory()
	{
		// The content browser lists the project's asset roots. Without a project
		// the engine's own assets are the only sensible root.
		if (!m_ProjectPath.empty())
			return;

		const std::filesystem::path engineAssets = FileSystem::Resolve("assets");
		if (std::filesystem::is_directory(engineAssets))
		{
			const std::string root = engineAssets.string();
			if (std::find(m_ContentDirectories.begin(), m_ContentDirectories.end(), root) == m_ContentDirectories.end())
				m_ContentDirectories.push_back(root);
		}
	}

	void EditorApplication::SyncAssetLibrary()
	{
		// m_ContentDirectories is rewritten whenever a project opens or closes,
		// and threading a refresh through every one of those sites is easier to
		// get wrong than to check. The desired roots are compared against the
		// ones the library was actually built from, so this is a no-op while
		// they already agree and costs one directory walk when they do not.
		std::vector<std::filesystem::path> desired;
		desired.reserve(m_ContentDirectories.size());
		for (const std::string& directory : m_ContentDirectories)
			desired.push_back(FileSystem::Resolve(directory));

		if (desired == m_AssetLibrary.GetSearchPaths())
			return;

		m_AssetLibrary.ClearSearchPaths();
		for (const std::filesystem::path& root : desired)
			m_AssetLibrary.AddSearchPath(root);

		FZ_LOG_INFO("Asset library: {} prefab(s) under {} root(s)", m_AssetLibrary.Refresh(), desired.size());
	}

	// ---------------------------------------------------------------------------
	// Viewport rendering
	// ---------------------------------------------------------------------------

	void EditorApplication::RenderScene(const Timestep& timestep, const uint32_t imageIndex)
	{
		UpdatePlayback(timestep);

		const glm::mat4 viewProjection = m_EditorCamera->GetViewProjectionMatrix();
		m_Renderer->BeginFrame(imageIndex, viewProjection, m_EditorCamera->GetPosition());

		// Shadows need a light-oriented projection; the editor's sun is fixed,
		// so an orthographic volume covering the working area is enough.
		const glm::vec3 lightDirection = glm::normalize(c_LightDirection);
		const glm::mat4 lightView = glm::lookAt(-lightDirection * 30.0f, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
		const glm::mat4 lightProjection = glm::ortho(-25.0f, 25.0f, -25.0f, 25.0f, 0.1f, 100.0f);
		m_Renderer->SetShadowViewProjection(lightProjection * lightView);

		for (const EntityInfo& info : m_Scene->GetEntities())
		{
			const Entity entity(*m_Scene, info.handle);

			MeshRendererComponent* const renderer = entity.TryGetComponent<MeshRendererComponent>();
			if (renderer == nullptr || renderer->GetMesh() == nullptr)
				continue;

			const TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();

			MeshDrawCommand draw;
			draw.Mesh = renderer->GetMesh();
			draw.Model = transform != nullptr ? transform->GetLocalMatrix() : glm::mat4(1.0f);
			draw.AlbedoFactor = renderer->GetAlbedoFactor();
			draw.MetallicFactor = renderer->GetMetallicFactor();
			draw.RoughnessFactor = renderer->GetRoughnessFactor();
			draw.AlbedoTexture = renderer->GetAlbedoTexture();
			draw.NormalTexture = renderer->GetNormalTexture();
			draw.MetallicRoughnessTexture = renderer->GetMetallicRoughnessTexture();

			m_Renderer->AddDraw(draw);
		}

		m_Renderer->EndFrame();
	}

	void EditorApplication::DrawGizmo()
	{
		const Entity entity = m_SelectedEntity;
		if (!EntityExists(*m_Scene, entity))
			return;

		TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
		if (transform == nullptr)
			return;

		ImGuiIO& io = ImGui::GetIO();
		if (io.WantCaptureMouse)
			return;

		const glm::mat4 view = m_EditorCamera->GetViewMatrix();
		const glm::mat4 projection = m_EditorCamera->GetProjectionMatrix();

		ImGuizmo::SetRect(0.0f, 0.0f, io.DisplaySize.x, io.DisplaySize.y);
		ImGuizmo::SetOrthographic(false);
		ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList());
		ImGuizmo::SetGizmoSizeClipSpace(0.15f);
		ImGuizmo::BeginFrame();

		if (m_ShowGrid)
		{
			const glm::vec3 position = GetEntityWorldPosition(entity);
			const glm::mat4 gridMatrix = glm::translate(glm::mat4(1.0f), position);
			ImGuizmo::DrawGrid(&view[0][0], &projection[0][0], &gridMatrix[0][0], c_GridSize);
		}

		const glm::mat4 localMatrix = transform->GetLocalMatrix();
		float matrix[16];
		std::memcpy(matrix, &localMatrix[0][0], sizeof(matrix));

		float snap[3] = {c_GizmoSnapTranslation, c_GizmoSnapRotation, c_GizmoSnapScale};
		const bool useSnap = Input::IsKeyDown(GLFW_KEY_LEFT_CONTROL);

		ImGuizmo::Manipulate(&view[0][0], &projection[0][0], ToImGuizmoOperation(m_GizmoOperation),
		                     ToImGuizmoMode(m_GizmoSpace), matrix, nullptr, useSnap ? snap : nullptr);

		if (ImGuizmo::IsUsing())
		{
			float translation[3];
			float rotation[3];
			float scale[3];
			ImGuizmo::DecomposeMatrixToComponents(matrix, translation, rotation, scale);

			const glm::vec3 newPosition(translation[0], translation[1], translation[2]);
			const glm::vec3 newScale(scale[0], scale[1], scale[2]);

			// ImGuizmo reports rotation in degrees on an unspecified Euler
			// order; recomposing through its own matrix keeps the round trip
			// consistent instead of guessing an axis order.
			glm::mat4 recomposed = glm::mat4(1.0f);
			ImGuizmo::RecomposeMatrixFromComponents(translation, rotation, scale, &recomposed[0][0]);

			const glm::mat3 rotationOnly = glm::mat3(recomposed);
			transform->SetPosition(newPosition);
			transform->SetScale(newScale);
			transform->SetRotation(NormalizeRotation(glm::quat_cast(rotationOnly)));
		}
	}

	// ---------------------------------------------------------------------------
	// Overlay: ImGui on top of the 3D scene
	// ---------------------------------------------------------------------------

	VkDescriptorPool EditorApplication::CreateDescriptorPool()
	{
		// ImGui allocates one sampled-image set per atlas plus a sampler set;
		// the counts below mirror imgui_impl_vulkan's own arithmetic so the
		// pool can never be exhausted by the backend's fixed usage.
		VkDescriptorPoolSize const poolSizes[] = {
		    {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE},
		    {VK_DESCRIPTOR_TYPE_SAMPLER, IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE},
		};

		VkDescriptorPoolCreateInfo createInfo{};
		createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		createInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
		createInfo.maxSets = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE + IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE;
		createInfo.poolSizeCount = static_cast<uint32_t>(std::size(poolSizes));
		createInfo.pPoolSizes = poolSizes;

		VkDescriptorPool pool = VK_NULL_HANDLE;
		CheckVk(vkCreateDescriptorPool(m_Device->GetVkLogicalDevice(), &createInfo, nullptr, &pool), "vkCreateDescriptorPool");
		return pool;
	}

	VkRenderPass EditorApplication::CreateRenderPass()
	{
		// One colour attachment: the swapchain image the scene pass already
		// drew into. The overlay LOADS rather than clears it so the 3D scene
		// stays visible behind the panels.
		VkAttachmentDescription attachment{};
		attachment.format = m_Device->GetBackbufferVkFormat();
		attachment.samples = VK_SAMPLE_COUNT_1_BIT;
		attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
		attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		// The image arrives in present layout from the tonemap pass and is
		// handed straight back to it, so both ends of the transition match.
		attachment.initialLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

		VkAttachmentReference colourReference{};
		colourReference.attachment = 0;
		colourReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

		VkSubpassDescription subpass{};
		subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
		subpass.colorAttachmentCount = 1;
		subpass.pColorAttachments = &colourReference;

		// EXTERNAL -> subpass 0: the image must become a colour attachment
		// before the overlay writes to it, and the subpass must finish before
		// the present reads it back.
		VkSubpassDependency dependency{};
		dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
		dependency.dstSubpass = 0;
		dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

		VkRenderPassCreateInfo createInfo{};
		createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
		createInfo.attachmentCount = 1;
		createInfo.pAttachments = &attachment;
		createInfo.subpassCount = 1;
		createInfo.pSubpasses = &subpass;
		createInfo.dependencyCount = 1;
		createInfo.pDependencies = &dependency;

		VkRenderPass renderPass = VK_NULL_HANDLE;
		CheckVk(vkCreateRenderPass(m_Device->GetVkLogicalDevice(), &createInfo, nullptr, &renderPass), "vkCreateRenderPass");
		return renderPass;
	}

	bool EditorApplication::InitOverlay()
	{
		ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		io.IniFilename = nullptr;
		io.LogFilename = nullptr;

		ImGui::StyleColorsDark();

		ImGui_ImplGlfw_InitForVulkan(GetWindow().GetHandle(), true);

		// The Vulkan backend bakes its graphics pipeline against the render
		// pass handed to it in PipelineInfoMain, so the render pass and the
		// descriptor pool must exist before Init, not after.
		m_OverlayDescriptorPool = CreateDescriptorPool();
		m_OverlayRenderPass = CreateRenderPass();

		CreateOverlayResources();

		ImGui_ImplVulkan_InitInfo initInfo{};
		initInfo.ApiVersion = VK_API_VERSION_1_2;
		initInfo.Instance = m_Device->GetVkInstance();
		initInfo.PhysicalDevice = m_Device->GetVkPhysicalDevice();
		initInfo.Device = m_Device->GetVkLogicalDevice();
		initInfo.QueueFamily = m_Device->GetGraphicsQueueFamily();
		initInfo.Queue = m_Device->GetGraphicsQueue();
		initInfo.DescriptorPool = m_OverlayDescriptorPool;
		initInfo.DescriptorPoolSize = 0;
		initInfo.MinImageCount = m_Device->GetBackbufferImageCount();
		initInfo.ImageCount = m_Device->GetBackbufferImageCount();
		initInfo.PipelineCache = VK_NULL_HANDLE;
		initInfo.PipelineInfoMain.RenderPass = m_OverlayRenderPass;
		initInfo.PipelineInfoMain.Subpass = 0;
		initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
		initInfo.UseDynamicRendering = false;
		initInfo.MinAllocationSize = 1024 * 1024;

		ImGui_ImplVulkan_Init(&initInfo);
		return true;
	}

	void EditorApplication::ShutdownOverlay()
	{
		DestroyOverlayResources();

		ImGui_ImplVulkan_Shutdown();
		ImGui_ImplGlfw_Shutdown();

		if (m_OverlayRenderPass != VK_NULL_HANDLE)
		{
			vkDestroyRenderPass(m_Device->GetVkLogicalDevice(), m_OverlayRenderPass, nullptr);
			m_OverlayRenderPass = VK_NULL_HANDLE;
		}

		if (m_OverlayDescriptorPool != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorPool(m_Device->GetVkLogicalDevice(), m_OverlayDescriptorPool, nullptr);
			m_OverlayDescriptorPool = VK_NULL_HANDLE;
		}

		ImGui::DestroyContext();
	}

	void EditorApplication::CreateOverlayResources()
	{
		VkDevice const device = m_Device->GetVkLogicalDevice();

		const uint32_t imageCount = m_Device->GetBackbufferImageCount();

		VkCommandPoolCreateInfo commandPoolCreateInfo{};
		commandPoolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		commandPoolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		CheckVk(vkCreateCommandPool(device, &commandPoolCreateInfo, nullptr, &m_OverlayCommandPool), "vkCreateCommandPool");

		for (size_t index = 0; index < c_OverlayBufferCount; ++index)
		{
			VkCommandBufferAllocateInfo allocateInfo{};
			allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
			allocateInfo.commandPool = m_OverlayCommandPool;
			allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
			allocateInfo.commandBufferCount = 1;
			CheckVk(vkAllocateCommandBuffers(device, &allocateInfo, &m_OverlayCommandBuffers[index]),
			        "vkAllocateCommandBuffers");
		}

		m_OverlayImageCount = imageCount;
		m_OverlayFramebuffers.assign(m_OverlayImageCount, VK_NULL_HANDLE);

		VkFramebufferCreateInfo framebufferCreateInfo{};
		framebufferCreateInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		framebufferCreateInfo.renderPass = m_OverlayRenderPass;
		framebufferCreateInfo.attachmentCount = 1;
		framebufferCreateInfo.layers = 1;
		framebufferCreateInfo.width = static_cast<uint32_t>(m_Device->GetWidth());
		framebufferCreateInfo.height = static_cast<uint32_t>(m_Device->GetHeight());

		for (uint32_t index = 0; index < m_OverlayImageCount; ++index)
		{
			const VkImageView imageView = m_Device->GetBackbufferImageView(index);

			framebufferCreateInfo.pAttachments = &imageView;
			CheckVk(vkCreateFramebuffer(device, &framebufferCreateInfo, nullptr, &m_OverlayFramebuffers[index]),
			        "vkCreateFramebuffer");
		}
	}

	void EditorApplication::DestroyOverlayResources()
	{
		VkDevice const device = m_Device->GetVkLogicalDevice();

		for (size_t index = 0; index < m_OverlayFramebuffers.size(); ++index)
		{
			if (m_OverlayFramebuffers[index] != VK_NULL_HANDLE)
			{
				vkDestroyFramebuffer(device, m_OverlayFramebuffers[index], nullptr);
				m_OverlayFramebuffers[index] = VK_NULL_HANDLE;
			}

			if (m_OverlayCommandBuffers[index] != VK_NULL_HANDLE)
			{
				vkFreeCommandBuffers(device, m_OverlayCommandPool, 1, &m_OverlayCommandBuffers[index]);
				m_OverlayCommandBuffers[index] = VK_NULL_HANDLE;
			}
		}

		if (m_OverlayCommandPool != VK_NULL_HANDLE)
		{
			vkDestroyCommandPool(device, m_OverlayCommandPool, nullptr);
			if (m_OverlaySubmitFence != VK_NULL_HANDLE)
			{
				vkDestroyFence(device, m_OverlaySubmitFence, nullptr);
				m_OverlaySubmitFence = VK_NULL_HANDLE;
			}

			m_OverlayCommandPool = VK_NULL_HANDLE;
		}
	}

	void EditorApplication::RenderOverlay(const uint32_t imageIndex)
	{
		// Command buffers round-robin over the frames in flight. Framebuffers
		// are per swapchain image: the overlay must draw into the very image
		// BeginFrame acquired, exactly as the nvrhi scene pass does.
		VkCommandBuffer const commandBuffer = m_OverlayCommandBuffers[m_OverlayFrameIndex];

		VkCommandBufferBeginInfo beginInfo{};
		beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		CheckVk(vkBeginCommandBuffer(commandBuffer, &beginInfo), "vkBeginCommandBuffer");

		// The scene pass already drew into this image, so the overlay loads
		// rather than clears it.
		VkClearValue clearValue{};
		clearValue.color = {{0.0f, 0.0f, 0.0f, 1.0f}};

		VkRenderPassBeginInfo renderPassBeginInfo{};
		renderPassBeginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		renderPassBeginInfo.renderPass = m_OverlayRenderPass;
		renderPassBeginInfo.framebuffer = m_OverlayFramebuffers[imageIndex];
		renderPassBeginInfo.renderArea = {
		    {0, 0}, {static_cast<uint32_t>(m_Device->GetWidth()), static_cast<uint32_t>(m_Device->GetHeight())}};
		renderPassBeginInfo.clearValueCount = 1;
		renderPassBeginInfo.pClearValues = &clearValue;

		vkCmdBeginRenderPass(commandBuffer, &renderPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);

		ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commandBuffer, VK_NULL_HANDLE);

		vkCmdEndRenderPass(commandBuffer);

		CheckVk(vkEndCommandBuffer(commandBuffer), "vkEndCommandBuffer");

		// The overlay's submit is not covered by nvrhi's present semaphore, so
		// it fences itself: wait the previous overlay submit before reusing the
		// command buffer, then signal this one.
		if (m_OverlaySubmitFence == VK_NULL_HANDLE)
		{
			VkFenceCreateInfo fenceCreateInfo{};
			fenceCreateInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
			fenceCreateInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
			CheckVk(vkCreateFence(m_Device->GetVkLogicalDevice(), &fenceCreateInfo, nullptr, &m_OverlaySubmitFence),
			        "vkCreateFence");
		}
		else
		{
			CheckVk(vkWaitForFences(m_Device->GetVkLogicalDevice(), 1, &m_OverlaySubmitFence, VK_TRUE, UINT64_MAX),
			        "vkWaitForFences");
		}

		VkSubmitInfo submitInfo{};
		submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submitInfo.commandBufferCount = 1;
		submitInfo.pCommandBuffers = &commandBuffer;

		CheckVk(vkQueueSubmit(m_Device->GetGraphicsQueue(), 1, &submitInfo, m_OverlaySubmitFence), "vkQueueSubmit");
	}

	// ---------------------------------------------------------------------------
	// Panels
	// ---------------------------------------------------------------------------

	void EditorApplication::DrawEditorDockspace()
	{
		const ImGuiViewport* const viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->WorkPos);
		ImGui::SetNextWindowSize(viewport->WorkSize);
		ImGui::SetNextWindowViewport(viewport->ID);

		ImGuiWindowFlags const hostFlags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
		                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		                                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
		                                   ImGuiWindowFlags_NoBackground;

		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

		ImGui::Begin("DockspaceHost", nullptr, hostFlags);

		ImGuiID dockspaceId = ImGui::GetID("FoundryDockspace");
		ImGuiID const rootNode = dockspaceId;
		if (!m_EditorLayoutBuilt)
		{
			m_EditorLayoutBuilt = true;

			ImGui::DockBuilderRemoveNode(dockspaceId);
			ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
			ImGui::DockBuilderSetNodeSize(dockspaceId, viewport->WorkSize);

			ImGuiID leftNode = ImGui::DockBuilderSplitNode(rootNode, ImGuiDir_Left, 0.22f, nullptr, &dockspaceId);
			ImGuiID rightNode = ImGui::DockBuilderSplitNode(dockspaceId, ImGuiDir_Right, 0.24f, nullptr, &dockspaceId);
			ImGuiID bottomNode = ImGui::DockBuilderSplitNode(dockspaceId, ImGuiDir_Down, 0.26f, nullptr, &dockspaceId);

			m_DockLeft = leftNode;
			m_DockRight = rightNode;
			m_DockBottom = bottomNode;

			ImGui::DockBuilderDockWindow("Hierarchy", leftNode);
			ImGui::DockBuilderDockWindow("Content Browser", leftNode);
			ImGui::DockBuilderDockWindow("Inspector", rightNode);
			ImGui::DockBuilderDockWindow("Statistics", bottomNode);

			ImGui::DockBuilderFinish(rootNode);
		}

		ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);

		ImGui::End();
		ImGui::PopStyleVar(3);

		DrawMenuBar();
		DrawHierarchyPanel();
		DrawContentBrowser();
		DrawInspectorPanel();
		DrawStatisticsPanel();
		DrawGizmo();
	}

	void EditorApplication::DrawMenuBar()
	{
		if (ImGui::BeginMainMenuBar())
		{
			if (ImGui::BeginMenu("File"))
			{
				if (ImGui::MenuItem("New Project"))
					NewProject();
				if (ImGui::MenuItem("Open Project...", nullptr, false))
					ImGui::OpenPopup("Open Project");
				if (ImGui::MenuItem("Save Project"))
					SaveProject();
				if (ImGui::MenuItem("Save Project As..."))
					ImGui::OpenPopup("Save Project As");
				if (ImGui::MenuItem("Export Project...", nullptr, false, !m_ProjectPath.empty()))
					ImGui::OpenPopup("Export Project");
				ImGui::Separator();
				if (ImGui::MenuItem("Exit"))
					m_Running = false;
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Edit"))
			{
				if (ImGui::MenuItem("Create Entity"))
					CreateEntity();
				if (ImGui::MenuItem("Delete Entity", nullptr, false, HasSelection()))
					DestroyEntity(m_SelectedEntity);
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Play"))
			{
				if (ImGui::MenuItem("Play", nullptr, m_Playing))
					Play();
				if (ImGui::MenuItem("Stop", nullptr, !m_Playing))
					Stop();
				ImGui::EndMenu();
			}

			if (ImGui::BeginMenu("Gizmo"))
			{
				if (ImGui::MenuItem("Translate", "1", m_GizmoOperation == GizmoOperation::Translate))
					SetGizmoOperation(GizmoOperation::Translate);
				if (ImGui::MenuItem("Rotate", "2", m_GizmoOperation == GizmoOperation::Rotate))
					SetGizmoOperation(GizmoOperation::Rotate);
				if (ImGui::MenuItem("Scale", "3", m_GizmoOperation == GizmoOperation::Scale))
					SetGizmoOperation(GizmoOperation::Scale);
				ImGui::Separator();
				if (ImGui::MenuItem("Local Space", nullptr, m_GizmoSpace == GizmoSpace::Local))
					SetGizmoSpace(GizmoSpace::Local);
				if (ImGui::MenuItem("World Space", nullptr, m_GizmoSpace == GizmoSpace::World))
					SetGizmoSpace(GizmoSpace::World);
				ImGui::Separator();
				if (ImGui::MenuItem("Show Grid", "G", m_ShowGrid))
					SetGridVisible(!m_ShowGrid);
				ImGui::EndMenu();
			}

			ImGui::EndMainMenuBar();
		}

		// The dialogs live outside the menu so their state survives a frame.
		static std::string openPath;
		static std::string savePath;
		static std::string exportPath;

		if (ImGui::BeginPopup("Open Project"))
		{
			ImGui::SetNextItemWidth(320.0f);
			char buffer[256];
			std::snprintf(buffer, sizeof(buffer), "%s", openPath.c_str());
			if (ImGui::InputText("##OpenPath", buffer, IM_ARRAYSIZE(buffer)))
				openPath = buffer;

			if (ImGui::Button("Open") && !openPath.empty())
			{
				OpenProject(openPath);
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}

		if (ImGui::BeginPopup("Save Project As"))
		{
			ImGui::SetNextItemWidth(320.0f);
			char saveBuffer[256];
			std::snprintf(saveBuffer, sizeof(saveBuffer), "%s", savePath.c_str());
			if (ImGui::InputText("##SavePath", saveBuffer, IM_ARRAYSIZE(saveBuffer)))
				savePath = saveBuffer;

			if (ImGui::Button("Save") && !savePath.empty())
			{
				SaveProjectAs(savePath);
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}

		if (ImGui::BeginPopup("Export Project"))
		{
			ImGui::SetNextItemWidth(320.0f);
			char exportBuffer[256];
			std::snprintf(exportBuffer, sizeof(exportBuffer), "%s", exportPath.c_str());
			if (ImGui::InputText("##ExportPath", exportBuffer, IM_ARRAYSIZE(exportBuffer)))
				exportPath = exportBuffer;

			if (ImGui::Button("Export") && !exportPath.empty())
			{
				ExportProject(exportPath);
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApplication::DrawHierarchyPanel()
	{
		ImGui::Begin("Hierarchy");

		if (ImGui::Button("Create Entity"))
			CreateEntity();

		ImGui::SameLine();
		if (ImGui::Button("Delete") && HasSelection())
		{
			DestroyEntity(m_SelectedEntity);
		}

		ImGui::Separator();

		// Double-click renames in place; the buffer is re-seeded whenever the
		// selection changes so stale text never leaks between entities.
		static entt::entity renameHandle = entt::null;
		static char renameBuffer[128] = {};

		for (const EntityInfo& info : m_Scene->GetEntities())
		{
			const Entity entity(*m_Scene, info.handle);
			const bool selected = HasSelection() && m_SelectedEntity == entity;

			if (ImGui::Selectable(info.name.c_str(), selected, ImGuiSelectableFlags_SpanAllColumns))
				SelectEntity(entity);


			if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
			{
				renameHandle = info.handle;
				std::snprintf(renameBuffer, sizeof(renameBuffer), "%s", info.name.c_str());
				ImGui::OpenPopup("RenameEntity");
			}
		}

		if (ImGui::BeginPopup("RenameEntity"))
		{
			ImGui::SetNextItemWidth(200.0f);
			if (ImGui::InputText("##Name", renameBuffer, IM_ARRAYSIZE(renameBuffer)))
			{
				if (renameHandle != entt::null)
					RenameEntity(Entity(*m_Scene, renameHandle), renameBuffer);
			}
			if (ImGui::Button("Rename"))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}

		ImGui::End();
	}

	void EditorApplication::DrawContentBrowser()
	{
		ImGui::Begin("Content Browser");

		if (m_ContentDirectories.empty())
		{
			ImGui::TextDisabled("No project open");
			ImGui::End();
			return;
		}

		for (const std::string& directory : m_ContentDirectories)
		{
			const std::filesystem::path root(directory);
			if (!std::filesystem::is_directory(root))
				continue;

			const std::string label = root.filename().string();
			if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
			{
				DrawContentDirectory(root);
				ImGui::TreePop();
			}
		}

		ImGui::End();
	}

	void EditorApplication::DrawContentDirectory(const std::filesystem::path& directory)
	{
		std::vector<std::filesystem::path> entries;

		std::error_code error;
		std::filesystem::directory_iterator iterator(directory, std::filesystem::directory_options::skip_permission_denied,
		                                             error);
		if (error)
			return;

		for (const std::filesystem::directory_entry& entry : iterator)
			entries.push_back(entry.path());

		std::sort(entries.begin(), entries.end());

		for (const std::filesystem::path& entry : entries)
		{
			const std::string label = entry.filename().string();

			if (std::filesystem::is_directory(entry))
			{
				if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
				{
					DrawContentDirectory(entry);
					ImGui::TreePop();
				}
				continue;
			}

			ImGui::Selectable(label.c_str(), false);
			if (ImGui::IsItemHovered())
			{
				std::string kind = "Asset";
				if (IsModelFile(entry))
					kind = "Model";
				else if (IsScriptFile(entry))
					kind = "Script";
				else if (IsAudioFile(entry))
					kind = "Audio";
				else if (IsTextureFile(entry))
					kind = "Texture";

				ImGui::SetTooltip("%s", kind.c_str());
			}
		}
	}

	void EditorApplication::DrawStatisticsPanel()
	{
		ImGui::Begin("Statistics");

		ImGui::Text("Frame time: %.2f ms", m_FPS > 0.0f ? 1000.0f / m_FPS : 0.0f);
		ImGui::Text("Frames: %llu", static_cast<unsigned long long>(m_FrameCount));
		ImGui::Text("Entities: %zu", m_Scene->GetEntities().size());
		ImGui::Text("Physics bodies: %zu", static_cast<size_t>(m_Scene->GetPhysicsWorld().GetNumBodies()));
		ImGui::Text("Draw calls: %zu", static_cast<size_t>(m_Renderer->GetDrawCount()));
		ImGui::Text("Resolution: %u x %u", m_Device->GetWidth(), m_Device->GetHeight());

		ImGui::Separator();
		ImGui::Text("Playing: %s", m_Playing ? "yes" : "no");
		ImGui::Text("Selected: %s", HasSelection() ? m_SelectedEntity.GetName().c_str() : "none");

		ImGui::End();
	}

	void EditorApplication::DrawInspectorPanel()
	{
		ImGui::Begin("Inspector");

		const Entity entity = m_SelectedEntity;
		if (!EntityExists(*m_Scene, entity))
		{
			ImGui::TextDisabled("Nothing selected");
			ImGui::End();
			return;
		}

		ImGui::TextUnformatted(entity.GetName().c_str());
		ImGui::Separator();

		// --- Transform -----------------------------------------------------
		if (TransformComponent* const transform = entity.TryGetComponent<TransformComponent>())
		{
			if (ImGui::TreeNode("Transform"))
			{
				glm::vec3 position = transform->GetPosition();
				if (ImGui::DragFloat3("Position", &position[0]))
					SetEntityPosition(entity, position);

				glm::vec3 scale = transform->GetScale();
				if (ImGui::DragFloat3("Scale", &scale[0]))
					SetEntityScale(entity, scale);

				glm::quat rotation = transform->GetRotation();
				glm::vec4 rotationValues(rotation.x, rotation.y, rotation.z, rotation.w);
				if (ImGui::DragFloat4("Rotation", &rotationValues[0], 0.01f, -1.0f, 1.0f))
					SetEntityRotation(entity, glm::quat(rotationValues));

				ImGui::TreePop();
			}
		}

		// --- Mesh renderer -------------------------------------------------
		if (MeshRendererComponent* const meshRenderer = entity.TryGetComponent<MeshRendererComponent>())
		{
			if (ImGui::TreeNode("Mesh Renderer"))
			{
				char meshPath[256];
				std::snprintf(meshPath, sizeof(meshPath), "%s", meshRenderer->GetMeshAssetPath().c_str());
				ImGui::SetNextItemWidth(-1.0f);
				if (ImGui::InputText("Mesh", meshPath, IM_ARRAYSIZE(meshPath)))
					AddMeshRenderer(entity, meshPath);

				glm::vec4 albedo = meshRenderer->GetAlbedoFactor();
				if (ImGui::DragFloat4("Albedo", &albedo[0]))
					meshRenderer->SetAlbedoFactor(albedo);

				float metallic = meshRenderer->GetMetallicFactor();
				if (ImGui::DragFloat("Metallic", &metallic, 0.01f, 0.0f, 1.0f))
					meshRenderer->SetMetallicFactor(metallic);

				float roughness = meshRenderer->GetRoughnessFactor();
				if (ImGui::DragFloat("Roughness", &roughness, 0.01f, 0.0f, 1.0f))
					meshRenderer->SetRoughnessFactor(roughness);

				ImGui::TreePop();
			}
		}

		// --- Camera --------------------------------------------------------
		if (CameraComponent* const camera = entity.TryGetComponent<CameraComponent>())
		{
			if (ImGui::TreeNode("Camera"))
			{
				float fieldOfView = camera->GetFOV();
				if (ImGui::DragFloat("FOV", &fieldOfView, 0.5f, 1.0f, 179.0f))
					camera->SetFOV(fieldOfView);

				float nearClip = camera->GetNearClip();
				if (ImGui::DragFloat("Near", &nearClip, 0.01f, 0.001f, 100.0f))
					camera->SetNearClip(nearClip);

				float farClip = camera->GetFarClip();
				if (ImGui::DragFloat("Far", &farClip, 1.0f, 1.0f, 10000.0f))
					camera->SetFarClip(farClip);

				ImGui::TreePop();
			}
		}

		// --- Rigid body ----------------------------------------------------
		if (RigidBodyComponent* const body = entity.TryGetComponent<RigidBodyComponent>())
		{
			if (ImGui::TreeNode("Rigid Body"))
			{
				float mass = body->GetMass();
				if (ImGui::DragFloat("Mass", &mass, 0.1f, 0.0f, 10000.0f))
					body->SetMass(mass);

				ImGui::Text("Shape: %s", ShapeTypeName(body->GetShapeType()));
				ImGui::Text("Motion: %s", MotionTypeName(body->GetMotionType()));

				ImGui::TreePop();
			}
		}

		// --- Audio source --------------------------------------------------
		if (AudioSourceComponent* const audio = entity.TryGetComponent<AudioSourceComponent>())
		{
			if (ImGui::TreeNode("Audio Source"))
			{
				float volume = audio->GetVolume();
				if (ImGui::DragFloat("Volume", &volume, 0.01f, 0.0f, 4.0f))
					audio->SetVolume(volume);

				float pitch = audio->GetPitch();
				if (ImGui::DragFloat("Pitch", &pitch, 0.01f, 0.0f, 4.0f))
					audio->SetPitch(pitch);

				bool looping = audio->IsLooping();
				if (ImGui::Checkbox("Looping", &looping))
					audio->SetLooping(looping);

				bool spatialized = audio->IsSpatializationEnabled();
				if (ImGui::Checkbox("Spatialized", &spatialized))
					audio->SetSpatializationEnabled(spatialized);

				if (ImGui::Button("Play") && audio->IsLoaded())
					audio->Play();
				ImGui::SameLine();
				if (ImGui::Button("Stop"))
					audio->Stop();

				ImGui::Text("File: %s", audio->GetFilePath().c_str());

				ImGui::TreePop();
			}
		}

		// --- Script --------------------------------------------------------
		if (ScriptComponent* const script = entity.TryGetComponent<ScriptComponent>())
		{
			if (ImGui::TreeNode("Script"))
			{
				char scriptPath[256];
				std::snprintf(scriptPath, sizeof(scriptPath), "%s", script->GetScriptPath().c_str());
				ImGui::SetNextItemWidth(-1.0f);
				ImGui::InputText("Script", scriptPath, IM_ARRAYSIZE(scriptPath));

				ImGui::TreePop();
			}
		}

		ImGui::End();
	}

	// ---------------------------------------------------------------------------
	// Overlay resource creation helpers (file-local, not header members)
	// ---------------------------------------------------------------------------
}