#pragma once

#include <Foundry/Core/Application.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/Scene.h>

#include <glm/glm.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Foundry
{
	class Device;
	class Renderer;
	struct glTFModel;
}

namespace FoundryRuntime
{
	// Scene::EntityInfo is nested; the alias keeps the frame loops readable,
	// exactly as the editor's header does.
	using EntityInfo = Foundry::Scene::EntityInfo;

	// -----------------------------------------------------------------------
	// The standalone game host.
	//
	// Loads a project, runs its scene and scripts, and renders with no editing
	// ability. This is what the editor's Export produces, and the only
	// executable shipped to players.
	//
	// The frame protocol mirrors the editor's minus the ImGui overlay:
	// Scene::Update drives scripting and physics, Device::BeginFrame acquires
	// an image, the renderer records the scene, and Device::EndFrame presents.
	// -----------------------------------------------------------------------
	class RuntimeApplication : public Foundry::Application
	{
	public:
		explicit RuntimeApplication(const Specification& specification);
		~RuntimeApplication() override;

		void OnUpdate(const Foundry::Timestep& timestep) override;

		// Reads project.json, points FileSystem at the project directory, loads
		// the scene it names, resolves its mesh assets and runs its start
		// script. Returns false only when the manifest cannot be read; a
		// missing scene or script leaves the rest of the open intact.
		bool OpenProject(const std::string& path);

		// Runs a Lua file against the scene's script state. Exposed so an agent
		// can drive a build through --script without editing project files.
		bool RunScript(const std::string& path);

		// Exits after this many simulated frames; 0 runs until the window
		// closes. Lets CI exercise the runtime to a real exit code instead of
		// waiting on a timeout kill.
		void SetFrameLimit(int frames);

	private:
		void PollWindow();
		void HandleFramebufferResize(int width, int height);
		void RenderScene(uint32_t imageIndex);
		void UpdateAudioListener();

		// A saved scene stores mesh PATHS, and nothing below the app layer
		// resolves them, so geometry has to be loaded before the first frame.
		void ResolveMeshAssets();
		Foundry::glTFModel* LoadModel(const std::string& path);

		// The scene's camera when it owns one, otherwise a fixed overview of
		// the origin so an empty project still renders something.
		bool FindSceneCamera();
		glm::mat4 GetViewProjectionMatrix() const;
		glm::vec3 GetCameraPosition() const;

		std::unique_ptr<Foundry::Device> m_Device;
		std::unique_ptr<Foundry::Renderer> m_Renderer;
		std::unique_ptr<Foundry::Scene> m_Scene;

		std::string m_ProjectPath;

		// MeshDrawCommand borrows mesh and texture pointers out of a model, so
		// every loaded model outlives the frames that referenced it.
		std::vector<std::unique_ptr<Foundry::glTFModel>> m_ModelKeepAlive;

		entt::entity m_Camera = entt::null;
		bool m_HasSceneCamera = false;

		int m_LastFramebufferWidth = 0;
		int m_LastFramebufferHeight = 0;

		int m_FrameLimit = 0;
		int m_FrameCount = 0;
	};
} // namespace FoundryRuntime
