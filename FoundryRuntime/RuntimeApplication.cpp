#include "RuntimeApplication.h"

#include <Foundry/Audio/AudioDevice.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Renderer/Device.h>
#include <Foundry/Renderer/Mesh.h>
#include <Foundry/Renderer/ModelLoader.h>
#include <Foundry/Renderer/Renderer.h>
#include <Foundry/Scene/CameraComponent.h>
#include <Foundry/Scene/MeshRendererComponent.h>
#include <Foundry/Scene/TransformComponent.h>
#include <Foundry/Scripting/ScriptBindings.h>
#include <Foundry/Scripting/ScriptComponent.h>

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>
#include <sol/sol.hpp>

#include <chrono>
#include <fstream>

namespace FoundryRuntime
{
	// Process-start reference for the startup attribution timers below.
	const std::chrono::steady_clock::time_point c_ProcessStart = std::chrono::steady_clock::now();

	double ElapsedMs()
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c_ProcessStart).count();
	}

	// The engine's types live in Foundry; importing them here keeps the frame
	// loops and component lookups unqualified, matching the editor.
	using namespace Foundry;

	namespace
	{
		constexpr glm::vec3 c_LightDirection{-0.35f, -1.0f, -0.25f};
		constexpr float c_LightIntensity = 1.6f;
		constexpr glm::vec4 c_LightColor{1.0f, 0.96f, 0.9f, 1.0f};

		// A project with no CameraComponent still has to render something, so
		// the fallback is a fixed three-quarter view of the origin.
		constexpr glm::vec3 c_FallbackCameraPosition{6.0f, 4.0f, 6.0f};
		constexpr float c_FallbackFOV = 45.0f;
	} // namespace

	RuntimeApplication::RuntimeApplication(const Specification& specification)
	    : Application(specification)
	    , m_Device(std::make_unique<Device>(GetWindow()))
	    , m_Renderer(std::make_unique<Renderer>(*m_Device))
	    , m_Scene(std::make_unique<Scene>())
	{
		{
			// Startup attribution: LoadEnvironment dominates this, and the
			// split says so on every launch rather than leaving a slow
			// startup to be re-diagnosed by hand.
			FZ_LOG_INFO("startup: Device/Renderer/Scene constructed in {:.0f} ms", ElapsedMs());
		}

		// OpenProject points FileSystem at the project directory; until one is
		// open, the working directory is the only sensible asset root.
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
	}

	RuntimeApplication::~RuntimeApplication() = default;

	bool RuntimeApplication::OpenProject(const std::string& path)
	{
		std::filesystem::path projectFile(path);

		// A directory is shorthand for the manifest inside it, matching the
		// editor's --project so both executables accept the same argument.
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

		// The scene manifest points at the scene file; a missing one starts an
		// empty scene rather than failing the whole open.
		const std::string scenePath = manifest.value("scene", std::string{});
		if (!scenePath.empty())
		{
			const std::filesystem::path resolvedScene = std::filesystem::weakly_canonical(projectDirectory / scenePath);
			if (!std::filesystem::exists(resolvedScene))
			{
				FZ_LOG_WARN("OpenProject: scene '{}' not found", resolvedScene.string());
			}
			else if (!m_Scene->LoadFromFile(resolvedScene))
			{
				FZ_LOG_WARN("OpenProject: scene '{}' failed to load", resolvedScene.string());
			}
		}

		// A saved scene stores mesh PATHS, and nothing below the app layer
		// resolves them, so geometry has to be loaded before the first frame.
		ResolveMeshAssets();

		FindSceneCamera();

		// The start script runs after the scene exists, so it can add entities
		// the saved scene does not contain.
		if (manifest.contains("settings") && manifest["settings"].is_object())
		{
			const std::string startScript = manifest["settings"].value("startScript", std::string{});
			if (!startScript.empty())
				RunScript(startScript);
		}

		FZ_LOG_INFO("Opened project '{}'", m_ProjectPath);
		return true;
	}

	void RuntimeApplication::SetFrameLimit(const int frames)
	{
		m_FrameLimit = frames > 0 ? frames : 0;
	}

	void RuntimeApplication::OnUpdate(const Timestep& timestep)
	{
		++m_FrameCount;

		PollWindow();

		// Scene::Update drives every component's OnUpdate — scripting included —
		// and then steps the physics world. It is the whole simulation.
		m_Scene->Update(timestep);

		UpdateAudioListener();

		const uint32_t imageIndex = m_Device->BeginFrame();

		RenderScene(imageIndex);

		// Device::EndFrame signals the present semaphore, presents the acquired
		// image and closes this frame's fence. No other layer calls it.
		m_Device->EndFrame(imageIndex);

		// Checked last so a limited run still renders its final frame.
		if (m_FrameLimit > 0 && m_FrameCount >= m_FrameLimit)
			m_Running = false;
	}

	void RuntimeApplication::PollWindow()
	{
		GLFWwindow* const window = GetWindow().GetHandle();

		if (glfwWindowShouldClose(window))
			m_Running = false;

		int framebufferWidth = 0;
		int framebufferHeight = 0;
		glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
		HandleFramebufferResize(framebufferWidth, framebufferHeight);
	}

	void RuntimeApplication::HandleFramebufferResize(const int width, const int height)
	{
		if (width == m_LastFramebufferWidth && height == m_LastFramebufferHeight)
			return;

		m_LastFramebufferWidth = width;
		m_LastFramebufferHeight = height;

		if (width <= 0 || height <= 0)
			return;

		// The scene camera owns its aspect ratio. Leaving it at the saved value
		// would stretch the image against the resized swapchain.
		if (m_HasSceneCamera)
		{
			const Entity entity(*m_Scene, m_Camera);
			if (CameraComponent* const camera = entity.TryGetComponent<CameraComponent>())
				camera->SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
		}

		m_Device->OnResize();
	}

	void RuntimeApplication::RenderScene(const uint32_t imageIndex)
	{
		m_Renderer->BeginFrame(imageIndex, GetViewProjectionMatrix(), GetCameraPosition());

		// Shadows need a light-oriented projection. The sun is fixed, so an
		// orthographic volume covering the working area is enough.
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

	void RuntimeApplication::UpdateAudioListener()
	{
		AudioDevice& audio = m_Scene->GetAudioDevice();

		const glm::vec3 position = GetCameraPosition();
		audio.SetListenerPosition(position);

		// Deriving the listener axes from the camera entity's own rotation keeps
		// spatialization correct while a script moves the camera. Column 1 is the
		// local +Y axis and column 2 the local +Z, so forward is -Z.
		if (m_HasSceneCamera)
		{
			const Entity entity(*m_Scene, m_Camera);
			const TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
			if (transform != nullptr)
			{
				const glm::mat4& local = transform->GetLocalMatrix();
				const glm::vec3 forward = glm::normalize(-glm::vec3(local[2]));
				const glm::vec3 up = glm::normalize(glm::vec3(local[1]));
				if (glm::length(forward) > 0.0f && glm::length(up) > 0.0f)
				{
					audio.SetListenerDirection(forward, up);
					return;
				}
			}
		}

		const glm::vec3 fallbackForward = glm::normalize(glm::vec3(0.0f) - position);
		audio.SetListenerDirection(fallbackForward, glm::vec3(0.0f, 1.0f, 0.0f));
	}

	void RuntimeApplication::ResolveMeshAssets()
	{
		for (const EntityInfo& info : m_Scene->GetEntities())
		{
			const Entity entity(*m_Scene, info.handle);

			MeshRendererComponent* const renderer = entity.TryGetComponent<MeshRendererComponent>();
			if (renderer == nullptr || renderer->GetMesh() != nullptr)
				continue;

			const std::string meshPath = renderer->GetMeshAssetPath();
			if (meshPath.empty())
				continue;

			glTFModel* const model = LoadModel(meshPath);
			if (model == nullptr || model->Meshes.empty())
			{
				FZ_LOG_WARN("ResolveMeshAssets: '{}' loaded no meshes", meshPath);
				continue;
			}

			renderer->SetMesh(std::move(model->Meshes.front()));

			// The component borrows material values and texture pointers out of
			// the model for the life of the frame, so the model itself has to
			// outlive it — that is what m_ModelKeepAlive is for.
			const int materialIndex = model->MeshMaterialIndices.empty() ? 0 : model->MeshMaterialIndices.front();
			if (materialIndex < 0 || materialIndex >= static_cast<int>(model->Materials.size()))
				continue;

			const glTFMaterial& material = *model->Materials[materialIndex];
			renderer->SetAlbedoFactor(material.AlbedoFactor);
			renderer->SetMetallicFactor(material.MetallicFactor);
			renderer->SetRoughnessFactor(material.RoughnessFactor);
			renderer->SetAlbedoTexture(material.AlbedoTexture.get());
			renderer->SetNormalTexture(material.NormalTexture.get());
			renderer->SetMetallicRoughnessTexture(material.MetallicRoughnessTexture.get());
		}
	}

	glTFModel* RuntimeApplication::LoadModel(const std::string& path)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);
		if (!std::filesystem::exists(resolved))
		{
			FZ_LOG_WARN("LoadModel: '{}' not found", path);
			return nullptr;
		}

		std::unique_ptr<glTFModel> model = ModelLoader::Load(m_Device->GetDevice(), "Runtime", resolved);
		if (model == nullptr)
			return nullptr;

		m_ModelKeepAlive.push_back(std::move(model));
		return m_ModelKeepAlive.back().get();
	}

	bool RuntimeApplication::RunScript(const std::string& path)
	{
		sol::state* const state = m_Scene->GetScriptBindings().GetState();
		if (state == nullptr)
			return false;

		const std::filesystem::path scriptPath = FileSystem::Resolve(path);
		if (!std::filesystem::exists(scriptPath))
		{
			FZ_LOG_ERROR("RunScript: '{}' not found", path);
			return false;
		}

		const std::string source = FileSystem::ReadFile(path);
		if (source.empty())
		{
			FZ_LOG_ERROR("RunScript: '{}' is empty or unreadable", path);
			return false;
		}

		// safe_script never panics; a load or runtime error comes back as an
		// invalid result carrying the message.
		const sol::protected_function_result result =
		    state->safe_script(source, sol::script_pass_on_error, scriptPath.string());
		if (!result.valid())
		{
			const sol::error error = result;
			FZ_LOG_ERROR("Script '{}': {}", scriptPath.string(), error.what());
			return false;
		}

		return true;
	}

	bool RuntimeApplication::FindSceneCamera()
	{
		m_HasSceneCamera = false;
		m_Camera = entt::null;

		for (const EntityInfo& info : m_Scene->GetEntities())
		{
			const Entity entity(*m_Scene, info.handle);
			if (entity.TryGetComponent<CameraComponent>() == nullptr)
				continue;

			m_Camera = info.handle;
			m_HasSceneCamera = true;

			// The first camera wins: a project with several is authored around
			// whichever one its creator placed first.
			FZ_LOG_INFO("Using scene camera '{}'", info.name);
			return true;
		}

		FZ_LOG_WARN("Scene has no CameraComponent; rendering a fixed overview of the origin");
		return false;
	}

	glm::mat4 RuntimeApplication::GetViewProjectionMatrix() const
	{
		if (m_HasSceneCamera)
		{
			const Entity entity(*m_Scene, m_Camera);
			const CameraComponent* const camera = entity.TryGetComponent<CameraComponent>();
			if (camera != nullptr)
				return camera->GetViewProjectionMatrix();
		}

		const float aspect = m_LastFramebufferWidth > 0 && m_LastFramebufferHeight > 0
		                         ? static_cast<float>(m_LastFramebufferWidth) / static_cast<float>(m_LastFramebufferHeight)
		                         : 16.0f / 9.0f;

		const glm::mat4 view = glm::lookAt(c_FallbackCameraPosition, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
		const glm::mat4 projection = glm::perspective(glm::radians(c_FallbackFOV), aspect, 0.1f, 1000.0f);
		return projection * view;
	}

	glm::vec3 RuntimeApplication::GetCameraPosition() const
	{
		if (m_HasSceneCamera)
		{
			const Entity entity(*m_Scene, m_Camera);
			const TransformComponent* const transform = entity.TryGetComponent<TransformComponent>();
			if (transform != nullptr)
				return transform->GetPosition();
		}

		return c_FallbackCameraPosition;
	}
} // namespace FoundryRuntime