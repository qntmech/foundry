// The VK_USE_PLATFORM_* macros select the platform surface declarations inside
// the Vulkan headers, and NOMINMAX keeps <windows.h> from replacing the
// std::min/std::max templates. Both must be defined before the first Vulkan
// include (Device.h pulls in <vulkan/vulkan.h>).
// VK_ENABLE_BETA_EXTENSIONS exposes the portability-subset feature struct,
// its sType enum value and the extension name macro, which MoltenVK and
// lavapipe need through VK_KHR_portability_subset.
#define VK_ENABLE_BETA_EXTENSIONS
// nvrhi compiles its Vulkan backend as the static library `nvrhi_vk`, so neither
// the Vulkan-Hpp dynamic dispatch storage nor its initialisation is compiled into
// nvrhi itself - both sit behind NVRHI_SHARED_LIBRARY_BUILD. VulkanDispatch.cpp
// supplies the storage for every executable; this translation unit initialises it
// before nvrhi::vulkan::createDevice() constructs the backend's device, queues and
// allocator, all of which call into Vulkan-Hpp enhanced mode.
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1

#if defined(_WIN32)
// VK_USE_PLATFORM_WIN32_KHR is deliberately NOT defined here. nvrhi's CMake
// exports it as a PUBLIC compile definition on nvrhi_vk, so it already arrives
// on the command line for every target linking the Vulkan backend -
// VulkanDispatch.cpp depends on that same propagation. Defining it again would
// be a redefinition with a different body (C4005), because /D gives the macro
// the value 1 while a bare #define gives it nothing.
#define GLFW_EXPOSE_NATIVE_WIN32
#define NOMINMAX
#elif defined(__APPLE__)
#define VK_USE_PLATFORM_METAL_EXT
#define VK_USE_PLATFORM_MACOS_MVK
#define GLFW_EXPOSE_NATIVE_COCOA
#else
#define VK_USE_PLATFORM_XLIB_KHR
#define VK_USE_PLATFORM_WAYLAND
#define GLFW_EXPOSE_NATIVE_X11
#define GLFW_EXPOSE_NATIVE_WAYLAND
#endif

#include "Foundry/Renderer/Device.h"

#include "Foundry/Platform/Window.h"

#include <nvrhi/validation.h>

// Vulkan-Hpp: the C++ bindings whose dynamic dispatcher nvrhi's static backend
// calls into. Must follow the VULKAN_HPP_DISPATCH_LOADER_DYNAMIC define above so
// the header declares the dispatcher as an extern reference to the single
// definition provided by VulkanDispatch.cpp.
#include <vulkan/vulkan.hpp>

#include <GLFW/glfw3.h>
// glfwGetWin32Window and friends come from the native header, not the
// platform-independent core header.
#include <GLFW/glfw3native.h>
// Surface extension name macros live in the platform-specific Vulkan headers.
#ifdef _WIN32
#include <vulkan/vulkan_win32.h>
#include <windows.h>
#elif defined(__APPLE__)
#include <vulkan/vulkan_metal.h>
#else
#include <vulkan/vulkan_wayland.h>
#include <vulkan/vulkan_xlib.h>
#endif

#if defined(__APPLE__)
#include <AppKit/AppKit.h>
#include <QuartzCore/CAMetalLayer.h>
#endif

#include <algorithm>
#include <cstring>
#include <format>
#include <vector>

namespace Foundry
{
	namespace
	{
		bool ContainsExtension(const std::vector<VkExtensionProperties>& extensions, const char* name)
		{
			return std::any_of(extensions.begin(), extensions.end(),
			                   [name](const VkExtensionProperties& extension)
			                   {
				                   return std::strcmp(extension.extensionName, name) == 0;
			                   });
		}

		// First queue family with both graphics and presentation support.
		uint32_t FindGraphicsQueueFamily(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface)
		{
			uint32_t familyCount = 0;
			vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &familyCount, nullptr);
			std::vector<VkQueueFamilyProperties> families(familyCount);
			vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &familyCount, families.data());

			for (uint32_t i = 0; i < familyCount; ++i)
			{
				if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0)
					continue;

				VkBool32 presentSupported = VK_FALSE;
				vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, i, surface, &presentSupported);
				if (presentSupported == VK_TRUE)
					return i;
			}
			return UINT32_MAX;
		}
	}

	Device::Device(Window& window) : m_Window(&window)
	{
		m_Width = static_cast<uint32_t>(window.GetWidth());
		m_Height = static_cast<uint32_t>(window.GetHeight());

		CreateInstance();
		CreateSurface(window);
		ChoosePhysicalDevice();
		CreateLogicalDevice();
		CreateNvrhiDevice();
		CreateSyncPrimitives();
		CreateSwapchain();
	}

	Device::~Device()
	{
		WaitForIdle();
		DestroySwapchain();

		for (VkSemaphore semaphore : m_AcquireSemaphores)
			vkDestroySemaphore(m_LogicalDevice, semaphore, nullptr);
		for (VkFence fence : m_InFlightFences)
			vkDestroyFence(m_LogicalDevice, fence, nullptr);

		m_VulkanDevice = nullptr;
		m_DeviceHandle = nullptr;
		vkDestroyDevice(m_LogicalDevice, nullptr);
		vkDestroySurfaceKHR(m_Instance, m_Surface, nullptr);
		vkDestroyInstance(m_Instance, nullptr);
	}

	void Device::CreateInstance()
	{
		uint32_t extensionCount = 0;
		vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
		std::vector<VkExtensionProperties> available(extensionCount);
		vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, available.data());

		m_InstanceExtensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);

		switch (glfwGetPlatform())
		{
#if defined(_WIN32)
			case GLFW_PLATFORM_WIN32:
				m_InstanceExtensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
				break;
#elif defined(__APPLE__)
			case GLFW_PLATFORM_COCOA:
				// MoltenVK: prefer the Metal surface; older versions only offer
				// the legacy macOS surface extension.
				m_UseMetalSurface = ContainsExtension(available, VK_EXT_METAL_SURFACE_EXTENSION_NAME);
				m_InstanceExtensions.push_back(m_UseMetalSurface ? VK_EXT_METAL_SURFACE_EXTENSION_NAME
				                                                 : VK_MVK_MACOS_SURFACE_EXTENSION_NAME);
				break;
#else
			case GLFW_PLATFORM_X11:
				m_InstanceExtensions.push_back(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
				break;
			case GLFW_PLATFORM_WAYLAND:
				m_InstanceExtensions.push_back(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME);
				break;
#endif
			default:
				FZ_CORE_ASSERT(false, "Unsupported GLFW platform for Vulkan surface creation");
				break;
		}

		const bool portability = ContainsExtension(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
		if (portability)
			m_InstanceExtensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);

		VkApplicationInfo applicationInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
		applicationInfo.pApplicationName = "Foundry";
		applicationInfo.applicationVersion = FZ_VERSION;
		applicationInfo.pEngineName = "Foundry Engine";
		applicationInfo.engineVersion = FZ_VERSION;
		applicationInfo.apiVersion = VK_API_VERSION_1_2;

		VkInstanceCreateInfo createInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
		createInfo.pApplicationInfo = &applicationInfo;
		createInfo.enabledExtensionCount = static_cast<uint32_t>(m_InstanceExtensions.size());
		createInfo.ppEnabledExtensionNames = m_InstanceExtensions.data();
		if (portability)
			createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;

		FZ_CORE_ASSERT(vkCreateInstance(&createInfo, nullptr, &m_Instance) == VK_SUCCESS,
		               "Failed to create the Vulkan instance");
	}

	void Device::CreateSurface(Window& window)
	{
		GLFWwindow* handle = window.GetHandle();

		switch (glfwGetPlatform())
		{
#if defined(_WIN32)
			case GLFW_PLATFORM_WIN32:
			{
				VkWin32SurfaceCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
				createInfo.hwnd = glfwGetWin32Window(handle);
				FZ_CORE_ASSERT(vkCreateWin32SurfaceKHR(m_Instance, &createInfo, nullptr, &m_Surface) == VK_SUCCESS,
				               "Failed to create the Win32 surface");
				break;
			}
#elif defined(__APPLE__)
			case GLFW_PLATFORM_COCOA:
			{
				NSWindow* nsWindow = reinterpret_cast<NSWindow*>(glfwGetCocoaWindow(handle));
				if (m_UseMetalSurface)
				{
					if (nsWindow.contentView.layer == nil)
						nsWindow.contentView.wantsLayer = YES;

					VkMetalSurfaceCreateInfoEXT createInfo{VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT};
					createInfo.pLayer = reinterpret_cast<CAMetalLayer*>(nsWindow.contentView.layer);
					FZ_CORE_ASSERT(vkCreateMetalSurfaceEXT(m_Instance, &createInfo, nullptr, &m_Surface) == VK_SUCCESS,
					               "Failed to create the Metal surface");
				}
				else
				{
					VkMacOSSurfaceCreateInfoMVK createInfo{VK_STRUCTURE_TYPE_MACOS_SURFACE_CREATE_INFO_MVK};
					createInfo.pView = nsWindow.contentView;
					FZ_CORE_ASSERT(vkCreateMacOSSurfaceMVK(m_Instance, &createInfo, nullptr, &m_Surface) == VK_SUCCESS,
					               "Failed to create the macOS surface");
				}
				break;
			}
#else
			case GLFW_PLATFORM_X11:
			{
				VkXlibSurfaceCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
				createInfo.dpy = glfwGetX11Display();
				createInfo.window = glfwGetX11Window(handle);
				FZ_CORE_ASSERT(vkCreateXlibSurfaceKHR(m_Instance, &createInfo, nullptr, &m_Surface) == VK_SUCCESS,
				               "Failed to create the Xlib surface");
				break;
			}
			case GLFW_PLATFORM_WAYLAND:
			{
				VkWaylandSurfaceCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR};
				createInfo.display = glfwGetWaylandDisplay();
				createInfo.surface = glfwGetWaylandWindow(handle);
				FZ_CORE_ASSERT(vkCreateWaylandSurfaceKHR(m_Instance, &createInfo, nullptr, &m_Surface) == VK_SUCCESS,
				               "Failed to create the Wayland surface");
				break;
			}
#endif
			default:
				break;
		}
	}

	void Device::ChoosePhysicalDevice()
	{
		uint32_t deviceCount = 0;
		vkEnumeratePhysicalDevices(m_Instance, &deviceCount, nullptr);
		FZ_CORE_ASSERT(deviceCount > 0, "No Vulkan physical devices found");

		std::vector<VkPhysicalDevice> devices(deviceCount);
		vkEnumeratePhysicalDevices(m_Instance, &deviceCount, devices.data());

		// Prefer a discrete GPU with a graphics+present queue family; fall
		// back to any device that has one (integrated or software rasterisers).
		for (const VkPhysicalDevice device : devices)
		{
			VkPhysicalDeviceProperties properties;
			vkGetPhysicalDeviceProperties(device, &properties);
			if (properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
				continue;

			if (FindGraphicsQueueFamily(device, m_Surface) != UINT32_MAX)
			{
				m_PhysicalDevice = device;
				break;
			}
		}

		if (m_PhysicalDevice == VK_NULL_HANDLE)
		{
			for (const VkPhysicalDevice device : devices)
			{
				if (FindGraphicsQueueFamily(device, m_Surface) != UINT32_MAX)
				{
					m_PhysicalDevice = device;
					break;
				}
			}
		}

		FZ_CORE_ASSERT(m_PhysicalDevice != VK_NULL_HANDLE, "No Vulkan physical device with a graphics+present queue family");

		vkGetPhysicalDeviceProperties(m_PhysicalDevice, &m_PhysicalDeviceProperties);
		vkGetPhysicalDeviceFeatures(m_PhysicalDevice, &m_PhysicalDeviceFeatures);
		m_GraphicsQueueFamily = FindGraphicsQueueFamily(m_PhysicalDevice, m_Surface);

		FZ_LOG_INFO("Vulkan device '{}' (queue family {})", m_PhysicalDeviceProperties.deviceName, m_GraphicsQueueFamily);
	}

	void Device::CreateLogicalDevice()
	{
		uint32_t deviceExtensionCount = 0;
		vkEnumerateDeviceExtensionProperties(m_PhysicalDevice, nullptr, &deviceExtensionCount, nullptr);
		std::vector<VkExtensionProperties> deviceExtensions(deviceExtensionCount);
		vkEnumerateDeviceExtensionProperties(m_PhysicalDevice, nullptr, &deviceExtensionCount, deviceExtensions.data());

		m_DeviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

		// Non-conforming implementations (MoltenVK, lavapipe) expose their
		// supported feature subset through VK_KHR_portability_subset.
		if (ContainsExtension(deviceExtensions, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME))
			m_DeviceExtensions.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);

		VkPhysicalDevicePortabilitySubsetFeaturesKHR portabilityFeatures{
		    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR};
		VkPhysicalDeviceFeatures2 features2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
		features2.pNext = &portabilityFeatures;
		vkGetPhysicalDeviceFeatures2(m_PhysicalDevice, &features2);

		m_PhysicalDeviceFeatures.samplerAnisotropy = VK_TRUE; // PBR and IBL need anisotropic filtering.

		const float queuePriority = 1.0f;
		VkDeviceQueueCreateInfo queueCreateInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
		queueCreateInfo.queueFamilyIndex = m_GraphicsQueueFamily;
		queueCreateInfo.queueCount = 1;
		queueCreateInfo.pQueuePriorities = &queuePriority;

		VkDeviceCreateInfo createInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
		createInfo.pNext = &features2;
		createInfo.queueCreateInfoCount = 1;
		createInfo.pQueueCreateInfos = &queueCreateInfo;
		createInfo.enabledExtensionCount = static_cast<uint32_t>(m_DeviceExtensions.size());
		createInfo.ppEnabledExtensionNames = m_DeviceExtensions.data();
		createInfo.pEnabledFeatures = &features2.features;

		FZ_CORE_ASSERT(vkCreateDevice(m_PhysicalDevice, &createInfo, nullptr, &m_LogicalDevice) == VK_SUCCESS,
		               "Failed to create the Vulkan logical device");
		vkGetDeviceQueue(m_LogicalDevice, m_GraphicsQueueFamily, 0, &m_GraphicsQueue);
	}

	void Device::CreateNvrhiDevice()
	{
		nvrhi::vulkan::DeviceDesc desc;
		desc.errorCB = &m_MessageCallback;
		desc.instance = m_Instance;
		desc.physicalDevice = m_PhysicalDevice;
		desc.device = m_LogicalDevice;
		desc.graphicsQueue = m_GraphicsQueue;
		desc.graphicsQueueIndex = static_cast<int>(m_GraphicsQueueFamily);
		desc.instanceExtensions = m_InstanceExtensions.data();
		desc.numInstanceExtensions = m_InstanceExtensions.size();
		desc.deviceExtensions = m_DeviceExtensions.data();
		desc.numDeviceExtensions = m_DeviceExtensions.size();

		// nvrhi's static backend leaves the Vulkan-Hpp dynamic dispatcher
		// uninitialised - its own init() call sits behind
		// NVRHI_SHARED_LIBRARY_BUILD, which a static nvrhi_vk never defines.
		// Populate it here, before the backend constructs its device, queues and
		// allocator, so every enhanced-mode call inside nvrhi_vk resolves through
		// the real loader instead of tripping Vulkan-Hpp's
		// "requires <VK_VERSION_1_0>" assertion on a null function pointer.
		VULKAN_HPP_DEFAULT_DISPATCHER.init(desc.instance, vkGetInstanceProcAddr, desc.device);

		m_DeviceHandle = nvrhi::vulkan::createDevice(desc);
		FZ_CORE_ASSERT(m_DeviceHandle != nullptr, "Failed to create the nvrhi Vulkan device");
		// RefCountPtr converts base -> derived only one way, so the concrete
		// Vulkan interface is recovered with an explicit downcast. The object
		// was just created by nvrhi::vulkan::createDevice, so this is safe.
		m_VulkanDevice = static_cast<nvrhi::vulkan::IDevice*>(m_DeviceHandle.Get());

#ifndef NDEBUG
		// Debug builds get nvrhi's validation proxy around the real device.
		m_DeviceHandle = nvrhi::validation::createValidationLayer(m_VulkanDevice);
#endif
	}

	void Device::CreateSyncPrimitives()
	{
		VkSemaphoreCreateInfo semaphoreCreateInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		VkFenceCreateInfo fenceCreateInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		fenceCreateInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

		for (uint32_t i = 0; i < s_MaxFramesInFlight; ++i)
		{
			m_AcquireSemaphores.push_back(VK_NULL_HANDLE);
			vkCreateSemaphore(m_LogicalDevice, &semaphoreCreateInfo, nullptr, &m_AcquireSemaphores.back());

			m_InFlightFences.push_back(VK_NULL_HANDLE);
			vkCreateFence(m_LogicalDevice, &fenceCreateInfo, nullptr, &m_InFlightFences.back());
		}
	}

	void Device::CreateSwapchain()
	{
		VkSurfaceCapabilitiesKHR capabilities;
		vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_PhysicalDevice, m_Surface, &capabilities);

		uint32_t formatCount = 0;
		vkGetPhysicalDeviceSurfaceFormatsKHR(m_PhysicalDevice, m_Surface, &formatCount, nullptr);
		std::vector<VkSurfaceFormatKHR> formats(formatCount);
		vkGetPhysicalDeviceSurfaceFormatsKHR(m_PhysicalDevice, m_Surface, &formatCount, formats.data());
		FZ_CORE_ASSERT(formatCount > 0, "Swap chain surface supports no formats");

		VkSurfaceFormatKHR chosenFormat = formats.front();
		for (const VkSurfaceFormatKHR& format : formats)
		{
			if (format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
			{
				chosenFormat = format;
				break;
			}
		}

		// nvrhi textures are described with nvrhi formats, while the surface
		// reports VkFormats; translate the handful the swapchain can pick.
		const auto toNvrhiFormat = [](VkFormat format)
		{
			switch (format)
			{
				case VK_FORMAT_B8G8R8A8_SRGB:
					return nvrhi::Format::SBGRA8_UNORM;
				case VK_FORMAT_B8G8R8A8_UNORM:
					return nvrhi::Format::BGRA8_UNORM;
				case VK_FORMAT_R8G8B8A8_SRGB:
					return nvrhi::Format::SRGBA8_UNORM;
				case VK_FORMAT_R8G8B8A8_UNORM:
					return nvrhi::Format::RGBA8_UNORM;
				default:
					return nvrhi::Format::BGRA8_UNORM;
			}
		};
		m_BackbufferFormat = toNvrhiFormat(chosenFormat.format);
		m_BackbufferVkFormat = chosenFormat.format;

		VkExtent2D extent = capabilities.currentExtent;
		if (extent.width == UINT32_MAX) // Suboptimal: the surface does not track the window.
		{
			const uint32_t windowWidth = static_cast<uint32_t>(m_Window->GetWidth());
			const uint32_t windowHeight = static_cast<uint32_t>(m_Window->GetHeight());
			extent.width = std::clamp(windowWidth, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
			extent.height = std::clamp(windowHeight, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
		}
		m_Width = extent.width;
		m_Height = extent.height;

		// Triple-buffer when the implementation allows it.
		const uint32_t maxImageCount =
		    capabilities.maxImageCount > 0 ? capabilities.maxImageCount : capabilities.minImageCount + 1;
		const uint32_t imageCount = std::min(capabilities.minImageCount + 1, maxImageCount);

		VkSwapchainCreateInfoKHR createInfo{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
		createInfo.surface = m_Surface;
		createInfo.minImageCount = imageCount;
		createInfo.imageFormat = chosenFormat.format;
		createInfo.imageColorSpace = chosenFormat.colorSpace;
		createInfo.imageExtent = extent;
		createInfo.imageArrayLayers = 1;
		createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		createInfo.queueFamilyIndexCount = 0;
		createInfo.pQueueFamilyIndices = nullptr;
		createInfo.preTransform = capabilities.currentTransform;
		createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		createInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR; // Vsync; always supported.
		createInfo.clipped = VK_TRUE;
		createInfo.oldSwapchain = VK_NULL_HANDLE;

		FZ_CORE_ASSERT(vkCreateSwapchainKHR(m_LogicalDevice, &createInfo, nullptr, &m_Swapchain) == VK_SUCCESS,
		               "Failed to create the swap chain");

		uint32_t swapchainImageCount = 0;
		vkGetSwapchainImagesKHR(m_LogicalDevice, m_Swapchain, &swapchainImageCount, nullptr);
		std::vector<VkImage> images(swapchainImageCount);
		vkGetSwapchainImagesKHR(m_LogicalDevice, m_Swapchain, &swapchainImageCount, images.data());

		m_SwapchainImages.resize(swapchainImageCount);
		for (uint32_t i = 0; i < swapchainImageCount; ++i)
		{
			nvrhi::TextureDesc textureDesc;
			textureDesc.setDimension(nvrhi::TextureDimension::Texture2D);
			textureDesc.setFormat(m_BackbufferFormat);
			textureDesc.setWidth(extent.width);
			textureDesc.setHeight(extent.height);
			textureDesc.setIsRenderTarget(true);
			textureDesc.setDebugName(std::format("Swap chain image {}", i));
			// nvrhi only ever sees this image as a colour attachment - the
			// present in EndFrame is a raw vkQueuePresentKHR it never observes -
			// so RenderTarget is the honest initial state. Left at Unknown it
			// logged "Unknown prior state" for the image on every frame.
			textureDesc.enableAutomaticStateTracking(nvrhi::ResourceStates::RenderTarget);

			m_SwapchainImages[i].m_Image = images[i];
			m_SwapchainImages[i].m_Texture =
			    m_DeviceHandle->createHandleForNativeTexture(nvrhi::ObjectTypes::VK_Image, images[i], textureDesc);
			m_SwapchainImages[i].m_Framebuffer = m_DeviceHandle->createFramebuffer(
			    nvrhi::FramebufferDesc().addColorAttachment(m_SwapchainImages[i].m_Texture.Get()));

			// nvrhi owns a view internally but exposes none, so the editor's
			// ImGui overlay creates its own over the same image.
			VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
			viewInfo.image = images[i];
			viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
			viewInfo.format = chosenFormat.format;
			viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
			FZ_CORE_ASSERT(vkCreateImageView(m_LogicalDevice, &viewInfo, nullptr, &m_SwapchainImages[i].m_ImageView) ==
			                   VK_SUCCESS,
			               "Failed to create a swap chain image view");
		}

		m_PresentSemaphores.resize(swapchainImageCount);
		VkSemaphoreCreateInfo semaphoreCreateInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		for (uint32_t i = 0; i < swapchainImageCount; ++i)
			vkCreateSemaphore(m_LogicalDevice, &semaphoreCreateInfo, nullptr, &m_PresentSemaphores[i]);
	}

	void Device::DestroySwapchain()
	{
		for (SwapchainImage& image : m_SwapchainImages)
		{
			if (image.m_ImageView != VK_NULL_HANDLE)
				vkDestroyImageView(m_LogicalDevice, image.m_ImageView, nullptr);

			image.m_ImageView = VK_NULL_HANDLE;
			image.m_Framebuffer = nullptr;
			image.m_Texture = nullptr;
			image.m_Image = VK_NULL_HANDLE;
		}
		m_SwapchainImages.clear();

		for (VkSemaphore semaphore : m_PresentSemaphores)
			vkDestroySemaphore(m_LogicalDevice, semaphore, nullptr);
		m_PresentSemaphores.clear();

		if (m_Swapchain != VK_NULL_HANDLE)
		{
			vkDestroySwapchainKHR(m_LogicalDevice, m_Swapchain, nullptr);
			m_Swapchain = VK_NULL_HANDLE;
		}
	}

	uint32_t Device::BeginFrame()
	{
		const uint32_t frame = m_CurrentFrame % s_MaxFramesInFlight;
		if (m_CurrentFrame >= s_MaxFramesInFlight)
			vkWaitForFences(m_LogicalDevice, 1, &m_InFlightFences[frame], VK_TRUE, UINT64_MAX);
		vkResetFences(m_LogicalDevice, 1, &m_InFlightFences[frame]);

		uint32_t imageIndex = 0;
		const VkResult acquireResult = vkAcquireNextImageKHR(m_LogicalDevice, m_Swapchain, UINT64_MAX,
		                                                     m_AcquireSemaphores[frame], VK_NULL_HANDLE, &imageIndex);
		FZ_CORE_ASSERT(acquireResult == VK_SUCCESS || acquireResult == VK_SUBOPTIMAL_KHR, "vkAcquireNextImageKHR failed");

		// Make everything nvrhi records on the graphics queue wait for the
		// acquired image before it is drawn into.
		m_VulkanDevice->queueWaitForSemaphore(nvrhi::CommandQueue::Graphics, m_AcquireSemaphores[frame], 0);
		return imageIndex;
	}

	void Device::EndFrame(uint32_t imageIndex)
	{
		FZ_CORE_ASSERT(imageIndex < m_SwapchainImages.size(), "Image index outside the swap chain");

		m_VulkanDevice->queueSignalSemaphore(nvrhi::CommandQueue::Graphics, m_PresentSemaphores[imageIndex], 0);

		VkPresentInfoKHR presentInfo{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
		presentInfo.waitSemaphoreCount = 1;
		presentInfo.pWaitSemaphores = &m_PresentSemaphores[imageIndex];
		presentInfo.swapchainCount = 1;
		presentInfo.pSwapchains = &m_Swapchain;
		presentInfo.pImageIndices = &imageIndex;
		vkQueuePresentKHR(m_GraphicsQueue, &presentInfo);

		// An empty submit signals this frame's fence once the queue has caught
		// up with everything submitted so far, including the present above.
		const uint32_t frame = m_CurrentFrame % s_MaxFramesInFlight;
		const VkSubmitInfo submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO};
		vkQueueSubmit(m_GraphicsQueue, 0, nullptr, m_InFlightFences[frame]);

		++m_CurrentFrame;
	}

	nvrhi::TextureHandle Device::GetBackbufferTexture(uint32_t imageIndex) const
	{
		FZ_CORE_ASSERT(imageIndex < m_SwapchainImages.size(), "Image index outside the swap chain");
		return m_SwapchainImages[imageIndex].m_Texture;
	}

	nvrhi::FramebufferHandle Device::GetBackbufferFramebuffer(uint32_t imageIndex) const
	{
		FZ_CORE_ASSERT(imageIndex < m_SwapchainImages.size(), "Image index outside the swap chain");
		return m_SwapchainImages[imageIndex].m_Framebuffer;
	}

	VkImageView Device::GetBackbufferImageView(uint32_t imageIndex) const
	{
		FZ_CORE_ASSERT(imageIndex < m_SwapchainImages.size(), "Image index outside the swap chain");
		return m_SwapchainImages[imageIndex].m_ImageView;
	}

	void Device::OnResize()
	{
		WaitForIdle();
		DestroySwapchain();
		CreateSwapchain();
	}

	void Device::WaitForIdle() const
	{
		if (m_DeviceHandle)
			m_DeviceHandle->waitForIdle();
		if (m_GraphicsQueue != VK_NULL_HANDLE)
			vkQueueWaitIdle(m_GraphicsQueue);
	}
}