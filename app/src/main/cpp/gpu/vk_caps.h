#pragma once
#include <vulkan/vulkan.h>
#include <cstring>
#include <string>
#include <vector>

namespace ps5::gpu {

enum class GpuVendor { Unknown, AdrenoStock, AdrenoTurnip, Mali, PowerVR, Xclipse };

inline const char* VendorName(GpuVendor v) {
    switch (v) {
        case GpuVendor::AdrenoStock:  return "Qualcomm Adreno (Stock Driver)";
        case GpuVendor::AdrenoTurnip: return "Qualcomm Adreno (Mesa Turnip)";
        case GpuVendor::Mali:         return "ARM Mali / Immortalis";
        case GpuVendor::PowerVR:      return "Imagination PowerVR";
        case GpuVendor::Xclipse:      return "Samsung Xclipse (AMD RDNA)";
        default:                      return "Unknown Mobile GPU";
    }
}

struct MobileVulkanCaps {
    std::string device_name;
    uint32_t api_version = 0;
    GpuVendor vendor = GpuVendor::Unknown;
    bool vulkan_1_3 = false;
    bool dynamic_rendering = false;
    bool subgroup_size_control = false;
    bool descriptor_buffer = false;
    bool graphics_pipeline_library = false;
    bool buffer_device_address = false;
    bool bc_texture_compression = false;
    bool geometry_shader = false;
    bool tessellation_shader = false;
    bool mesh_shader = false;
    bool ray_query = false;
    uint32_t min_subgroup_size = 0;
    uint32_t max_subgroup_size = 0;
};

inline MobileVulkanCaps ProbeMobileVulkan(VkPhysicalDevice phys) {
    MobileVulkanCaps caps{};

    VkPhysicalDeviceSubgroupSizeControlProperties sg_props{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES, nullptr};
    VkPhysicalDeviceDriverProperties drv_props{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES, &sg_props};
    VkPhysicalDeviceProperties2 props2{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &drv_props};
    vkGetPhysicalDeviceProperties2(phys, &props2);

    const auto& p = props2.properties;
    caps.device_name = p.deviceName;
    caps.api_version = p.apiVersion;
    caps.vulkan_1_3 = (p.apiVersion >= VK_API_VERSION_1_3);
    caps.min_subgroup_size = sg_props.minSubgroupSize;
    caps.max_subgroup_size = sg_props.maxSubgroupSize;

    if (p.vendorID == 0x5143) {
        caps.vendor = (drv_props.driverID == VK_DRIVER_ID_MESA_TURNIP)
                          ? GpuVendor::AdrenoTurnip
                          : GpuVendor::AdrenoStock;
    } else if (p.vendorID == 0x13B5) {
        caps.vendor = GpuVendor::Mali;
    } else if (p.vendorID == 0x1010) {
        caps.vendor = GpuVendor::PowerVR;
    } else if (p.vendorID == 0x144D || p.vendorID == 0x1002) {
        caps.vendor = GpuVendor::Xclipse;
    }

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, nullptr};
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f12};
    vkGetPhysicalDeviceFeatures2(phys, &f2);

    caps.dynamic_rendering      = (f13.dynamicRendering == VK_TRUE);
    caps.subgroup_size_control  = (f13.subgroupSizeControl == VK_TRUE);
    caps.buffer_device_address  = (f12.bufferDeviceAddress == VK_TRUE);
    caps.bc_texture_compression = (f2.features.textureCompressionBC == VK_TRUE);
    caps.geometry_shader        = (f2.features.geometryShader == VK_TRUE);
    caps.tessellation_shader    = (f2.features.tessellationShader == VK_TRUE);

    uint32_t ext_count = 0;
    vkEnumerateDeviceExtensionProperties(phys, nullptr, &ext_count, nullptr);
    std::vector<VkExtensionProperties> exts(ext_count);
    if (ext_count > 0) {
        vkEnumerateDeviceExtensionProperties(phys, nullptr, &ext_count, exts.data());
    }

    for (const auto& ext : exts) {
        if (std::strcmp(ext.extensionName, "VK_EXT_descriptor_buffer") == 0)
            caps.descriptor_buffer = true;
        else if (std::strcmp(ext.extensionName, "VK_EXT_graphics_pipeline_library") == 0)
            caps.graphics_pipeline_library = true;
        else if (std::strcmp(ext.extensionName, "VK_EXT_mesh_shader") == 0)
            caps.mesh_shader = true;
        else if (std::strcmp(ext.extensionName, "VK_KHR_ray_query") == 0)
            caps.ray_query = true;
    }

    return caps;
}

} // namespace ps5::gpu
