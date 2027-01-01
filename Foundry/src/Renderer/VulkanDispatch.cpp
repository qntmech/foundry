// nvrhi compiles its Vulkan backend as the static library `nvrhi_vk`, and
// nvrhi's own vulkan-device.cpp defines the Vulkan-Hpp dynamic dispatch storage
// only when nvrhi itself is built shared (the definition is guarded by
// NVRHI_SHARED_LIBRARY_BUILD). A consumer of the static backend must therefore
// provide vk::detail::defaultDispatchLoaderDynamic in exactly one translation
// unit of the program. This file is compiled into the Foundry library, which is
// linked into FoundryTests, FoundryEditor and FoundryRuntime, so each
// executable receives exactly one definition.
//
// VK_USE_PLATFORM_WIN32_KHR arrives through nvrhi_vk's PUBLIC interface, so the
// DispatchLoaderDynamic defined here has the same layout as the one nvrhi's
// backend objects were compiled against.
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#include <vulkan/vulkan.hpp>

VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE
