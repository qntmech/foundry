#pragma once

#include "EditorCamera.h"

#include <Foundry/Assets/AssetLibrary.h>
#include <Foundry/Core/Application.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/Scene.h>

#include <glm/glm.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <vulkan/vulkan.h>

#include <array>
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

namespace FoundryEditor
{
	// Which transform channel the viewport gizmo manipulates.
	enum class GizmoOperation
	{
		Translate,
		Rotate,
		Scale,
	};

	// Whether gizmo axes follow the entity's own rotation or the world axes.
	enum class GizmoSpace
	{
		Local,
		World,
	};

	// -----------------------------------------------------------------------
	// The editor application.
	//
	// Owns every subsystem the interface drives: the scene, the render device,
	// the renderer, and the ImGui overlay drawn on top of the viewport.
	//
	// Two rules keep it honest:
	//   * A panel never reaches past the editing methods below, so the GUI and
	//     the automation API share exactly one implementation of every edit.
	//   * The ImGui GLFW backend installs the window callbacks for the whole
	//     window, so window close and framebuffer resize are polled here
	//     rather than subscribed to through the event bus.
	// -----------------------------------------------------------------------
	class EditorApplication : public Foundry::Application
	{
	public:
		explicit EditorApplication(const Specification& specification);
		~EditorApplication() override;

		void OnUpdate(const Foundry::Timestep& timestep) override;

		// --- Subsystem access (panels and the automation API) -------------
		Foundry::Scene& GetScene() { return *m_Scene; }
		Foundry::Device& GetRenderDevice() { return *m_Device; }
		Foundry::Renderer& GetRenderer() { return *m_Renderer; }
		EditorCamera& GetViewportCamera() { return *m_EditorCamera; }

		// --- Selection -----------------------------------------------------
		void SelectEntity(const Foundry::Entity& entity);
		Foundry::Entity GetSelectedEntity() const { return m_SelectedEntity; }
		bool HasSelection() const { return m_SelectedEntity.IsValid(); }

		// --- Playback ------------------------------------------------------
		// Playing snapshots the scene, runs the simulation, and restores the
		// snapshot on stop, so editing never fights the simulation.
		void Play();
		void Stop();
		bool IsPlaying() const { return m_Playing; }

		// --- Project -------------------------------------------------------
		void NewProject();
		bool OpenProject(const std::string& path);
		bool SaveProject();
		bool SaveProjectAs(const std::string& path);
		const std::string& GetProjectPath() const { return m_ProjectPath; }

		// Bakes the open project into a distributable folder: the runtime
		// executable, the loader DLLs beside it, and every directory the game
		// reads, laid out exactly as the project expects. The runtime is found
		// beside this executable, which is where every preset puts it, so the
		// caller never has to say where to look.
		bool ExportProject(const std::string& outputDirectory);

		// --- Scene editing -------------------------------------------------
		// Every mutation the hierarchy and inspector panels perform lives
		// here, so the automation API calls the exact same code paths.
		Foundry::Entity CreateEntity(const std::string& name = {});
		void DestroyEntity(const Foundry::Entity& entity);
		void RenameEntity(const Foundry::Entity& entity, const std::string& name);
		void SetEntityPosition(const Foundry::Entity& entity, const glm::vec3& position);
		void SetEntityRotation(const Foundry::Entity& entity, const glm::quat& rotation);
		void SetEntityScale(const Foundry::Entity& entity, const glm::vec3& scale);
		void AddMeshRenderer(const Foundry::Entity& entity, const std::string& meshPath);
		void AddScript(const Foundry::Entity& entity, const std::string& scriptPath);

		// --- Automation ------------------------------------------------
		// Runs a Lua file against the scene's script state. Every editing
		// call a script can make is one the panels make as well, so a scene
		// built by script is indistinguishable from one built by hand.
		void RunAutomationScript(const std::string& path);

		// --- Viewport preferences ------------------------------------------
		void SetGizmoOperation(const GizmoOperation operation) { m_GizmoOperation = operation; }
		GizmoOperation GetGizmoOperation() const { return m_GizmoOperation; }
		void SetGizmoSpace(const GizmoSpace space) { m_GizmoSpace = space; }
		GizmoSpace GetGizmoSpace() const { return m_GizmoSpace; }
		void SetGridVisible(const bool visible) { m_ShowGrid = visible; }
		bool IsGridVisible() const { return m_ShowGrid; }

	private:
		// Frame
		void PollWindow();
		void HandleFramebufferResize(int width, int height);
		void UpdatePlayback(const Foundry::Timestep& timestep);
		void UpdateViewportCamera(const Foundry::Timestep& timestep);
		void RenderScene(const Foundry::Timestep& timestep, uint32_t imageIndex);
		void RenderOverlay(uint32_t imageIndex);

		// Panels
		void DrawMenuBar();
		void DrawHierarchyPanel();
		void DrawContentBrowser();
		void DrawContentDirectory(const std::filesystem::path& directory);
		void DrawInspectorPanel();
		void DrawStatisticsPanel();
		void DrawGizmo();

		// The dockspace is built once on the first frame and then left entirely
		// to the user; re-running the builder would snap the layout back every
		// time a panel is dragged.
		void DrawEditorDockspace();

		// Framebuffers depend on the swap chain's image views, so they are
		// rebuilt separately from the rest of the overlay on resize.
		void RebuildOverlayFramebuffers();

		// Editing helpers. Every one of these is reachable from a panel and
		// from the automation API alike, which is what makes a scripted scene
		// indistinguishable from a hand-built one.
		glm::vec3 GetEntityWorldPosition(const Foundry::Entity& entity) const;
		Foundry::glTFModel* LoadModel(const std::string& path);
		void RefreshContentDirectory();
		// Rebuilds m_AssetLibrary from m_ContentDirectories, but only when the
		// roots actually changed -- see the definition.
		void SyncAssetLibrary();
		void RegisterAutomationBindings();

		// MeshRendererComponent holds raw Texture pointers into the model's
		// materials, so every loaded model is retained for the process lifetime
		// rather than being torn down when the entity that used it is destroyed.
		std::vector<std::unique_ptr<Foundry::glTFModel>> m_ModelKeepAlive;

		// ImGui / Vulkan overlay. nvrhi exposes no native command buffer, so
		// the editor records and submits its own pass for the ImGui overlay.
		bool InitOverlay();
		void ShutdownOverlay();
		void DestroyOverlayResources();
		void CreateOverlayResources();

		// The Vulkan backend bakes its graphics pipeline against the render
		// pass handed to it in PipelineInfoMain, so both exist before Init.
		VkDescriptorPool CreateDescriptorPool();
		VkRenderPass CreateRenderPass();

		std::unique_ptr<Foundry::Device> m_Device;
		std::unique_ptr<Foundry::Renderer> m_Renderer;
		std::unique_ptr<Foundry::Scene> m_Scene;
		std::unique_ptr<EditorCamera> m_EditorCamera;

		// A ring of two command buffers: at frame N the previous frame's work
		// may still be in flight, so a single buffer would be re-recorded
		// underneath a live submission.
		VkCommandPool m_OverlayCommandPool = VK_NULL_HANDLE;
		// RenderOverlay submits on the queue the present waits on, but
		// nvrhi signals its present semaphore before that submit lands,
		// so the overlay carries its own fence.
		VkFence m_OverlaySubmitFence = VK_NULL_HANDLE;
		std::array<VkCommandBuffer, 2> m_OverlayCommandBuffers{VK_NULL_HANDLE, VK_NULL_HANDLE};
		VkDescriptorPool m_OverlayDescriptorPool = VK_NULL_HANDLE;
		VkRenderPass m_OverlayRenderPass = VK_NULL_HANDLE;
		std::vector<VkFramebuffer> m_OverlayFramebuffers;
		uint32_t m_OverlayImageCount = 0;
		uint32_t m_OverlayFrameIndex = 0;

		// Editor state.
		Foundry::Entity m_SelectedEntity;
		bool m_Playing = false;
		nlohmann::json m_PlaybackSnapshot;
		GizmoOperation m_GizmoOperation = GizmoOperation::Translate;
		GizmoSpace m_GizmoSpace = GizmoSpace::World;
		bool m_ShowGrid = true;

		// Rolling frame statistics shown in the statistics panel. m_FPS is an
		// exponential moving average; m_FrameCount is monotonic.
		float m_FPS = 0.0f;
		uint64_t m_FrameCount = 0;

		// Project state.
		std::string m_ProjectPath;
		// Asset roots the content browser walks. A project may list several;
		// each is resolved relative to the directory holding project.json.
		std::vector<std::string> m_ContentDirectories;
		// Prefab cache over m_ContentDirectories. Kept in step by
		// SyncAssetLibrary rather than at every site that rewrites the roots.
		Foundry::AssetLibrary m_AssetLibrary;

		// Last observed framebuffer size. Resizes are detected by polling
		// because the ImGui GLFW backend owns the window callbacks.
		int m_LastFramebufferWidth = 0;
		int m_LastFramebufferHeight = 0;

		// The dock layout is built once; rebuilding it every frame would
		// discard whatever arrangement the user dragged into place.
		bool m_EditorLayoutBuilt = false;

		// Dock nodes seeded on the first frame. Panels dock into these rather
		// than calling SetNextWindowDockID with a window ID, which would let
		// ImGui place them wherever the cursor happened to be.
		ImGuiID m_DockLeft = 0;
		ImGuiID m_DockRight = 0;
		ImGuiID m_DockBottom = 0;
	};
}