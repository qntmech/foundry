#pragma once

#include "Foundry/Core/Base.h"
#include "Foundry/Core/Log.h"

#include <nvrhi/nvrhi.h>
#include <nvrhi/vulkan.h>
#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace Foundry
{
	class Window;

	// Vulkan device and swap chain layer on top of nvrhi.
	//
	// This generation of nvrhi wraps an application-provided VkInstance,
	// VkPhysicalDevice and VkDevice, but it creates neither a swap chain nor
	// presentation: Foundry owns the surface, the swap chain and the
	// acquire/present synchronisation, and hands nvrhi wrappers around the
	// native swap chain images (createHandleForNativeTexture). Everything
	// above this layer (renderer, editor viewport, runtime) only ever sees
	// nvrhi handles.
	class Device
	{
	public:
		explicit Device(Window& window);
		~Device();

		// Non-copyable, non-movable: owns the Vulkan device and swap chain.
		Device(const Device&) = delete;
		Device& operator=(const Device&) = delete;

		nvrhi::IDevice* GetDevice() const { return m_DeviceHandle.Get(); }

		VkInstance GetVkInstance() const { return m_Instance; }
		VkPhysicalDevice GetVkPhysicalDevice() const { return m_PhysicalDevice; }
		VkDevice GetVkLogicalDevice() const { return m_LogicalDevice; }
		VkQueue GetGraphicsQueue() const { return m_GraphicsQueue; }
		uint32_t GetGraphicsQueueFamily() const { return m_GraphicsQueueFamily; }
		VkSurfaceKHR GetVkSurface() const { return m_Surface; }
		const VkPhysicalDeviceProperties& GetPhysicalDeviceProperties() const { return m_PhysicalDeviceProperties; }

		// Per-frame swap chain access. BeginFrame acquires the next image and
		// returns its index; render into GetBackbufferFramebuffer(index), then
		// present with EndFrame(index).
		uint32_t BeginFrame();
		void EndFrame(uint32_t imageIndex);

		nvrhi::TextureHandle GetBackbufferTexture(uint32_t imageIndex) const;
		nvrhi::FramebufferHandle GetBackbufferFramebuffer(uint32_t imageIndex) const;

		// Native handles for code that renders outside nvrhi (the editor's ImGui
		// overlay). The image view shares the swapchain image's lifetime, so it
		// is only valid until the next OnResize().
		VkImageView GetBackbufferImageView(uint32_t imageIndex) const;
		VkFormat GetBackbufferVkFormat() const { return m_BackbufferVkFormat; }
		uint32_t GetBackbufferImageCount() const { return static_cast<uint32_t>(m_SwapchainImages.size()); }

		uint32_t GetWidth() const { return m_Width; }
		uint32_t GetHeight() const { return m_Height; }
		nvrhi::Format GetBackbufferFormat() const { return m_BackbufferFormat; }

		// Recreates the swap chain at the window's current framebuffer size.
		void OnResize();

		void WaitForIdle() const;

	private:
		// Routes nvrhi device messages into Foundry's logging system.
		class MessageCallback final : public nvrhi::IMessageCallback
		{
		public:
			void message(nvrhi::MessageSeverity severity, const char* messageText) override
			{
				switch (severity)
				{
					case nvrhi::MessageSeverity::Info:
						FZ_LOG_INFO("[nvrhi] {}", messageText);
						break;
					case nvrhi::MessageSeverity::Warning:
						FZ_LOG_WARN("[nvrhi] {}", messageText);
						break;
					case nvrhi::MessageSeverity::Error:
						FZ_LOG_ERROR("[nvrhi] {}", messageText);
						break;
					case nvrhi::MessageSeverity::Fatal:
						FZ_LOG_ERROR("[nvrhi] {} (fatal)", messageText);
						break;
				}
			}
		};

		struct SwapchainImage
		{
			VkImage m_Image = VK_NULL_HANDLE;
			VkImageView m_ImageView = VK_NULL_HANDLE;
			nvrhi::TextureHandle m_Texture;
			nvrhi::FramebufferHandle m_Framebuffer;
		};

		void CreateInstance();
		void CreateSurface(Window& window);
		void ChoosePhysicalDevice();
		void CreateLogicalDevice();
		void CreateNvrhiDevice();
		void CreateSyncPrimitives();
		void CreateSwapchain();
		void DestroySwapchain();

		Window* m_Window = nullptr;

		// The validation proxy wraps the real device in debug builds, so the
		// underlying device is kept separately for the queue/semaphore helpers
		// that only exist on nvrhi::vulkan::IDevice.
		nvrhi::DeviceHandle m_DeviceHandle;
		nvrhi::vulkan::IDevice* m_VulkanDevice = nullptr;
		MessageCallback m_MessageCallback;

		VkInstance m_Instance = VK_NULL_HANDLE;
		VkSurfaceKHR m_Surface = VK_NULL_HANDLE;
		VkPhysicalDevice m_PhysicalDevice = VK_NULL_HANDLE;
		VkPhysicalDeviceProperties m_PhysicalDeviceProperties = {};
		VkPhysicalDeviceFeatures m_PhysicalDeviceFeatures = {};
		VkDevice m_LogicalDevice = VK_NULL_HANDLE;
		VkQueue m_GraphicsQueue = VK_NULL_HANDLE;
		uint32_t m_GraphicsQueueFamily = 0;

		VkSwapchainKHR m_Swapchain = VK_NULL_HANDLE;
		std::vector<SwapchainImage> m_SwapchainImages;
		std::vector<VkSemaphore> m_AcquireSemaphores; // One per frame in flight.
		std::vector<VkSemaphore> m_PresentSemaphores; // One per swap chain image.
		std::vector<VkFence> m_InFlightFences;
		uint32_t m_CurrentFrame = 0;
		static constexpr uint32_t s_MaxFramesInFlight = 2;

		uint32_t m_Width = 0;
		uint32_t m_Height = 0;
		nvrhi::Format m_BackbufferFormat = nvrhi::Format::BGRA8_UNORM;
		VkFormat m_BackbufferVkFormat = VK_FORMAT_B8G8R8A8_SRGB;
		bool m_UseMetalSurface = false; // MoltenVK surface variant (macOS only).

		std::vector<const char*> m_InstanceExtensions;
		std::vector<const char*> m_DeviceExtensions;
	};
}