/*
 * Copyright © 2026 Alhkxsj
 * SPDX-License-Identifier: MIT
 */

#ifndef PANVK_KBASE_DEVICE_H
#define PANVK_KBASE_DEVICE_H

#include <stdbool.h>
#include <vulkan/vulkan_core.h>

struct panvk_instance;
struct panvk_physical_device;
struct vk_properties;
struct pan_kmod_dev;
struct pan_kmod_allocator;
struct vk_device_extension_table;
struct vk_features;

#define PANVK_KBASE_PATH_SIZE 64

enum panvk_kbase_selection {
   PANVK_KBASE_SELECTION_DEFAULT,
   PANVK_KBASE_SELECTION_EXPLICIT,
   PANVK_KBASE_SELECTION_INVALID,
};

/* WSI mode of a kbase physical device.
 *
 * The instance always routes surface creation through wsi_instance_entrypoints
 * and, for an explicit kbase selection, advertises the VK_KHR_surface family of
 * instance extensions (see panvk_kbase_instance_extensions).  The kbase
 * physical device therefore has to register the matching physical-device WSI
 * entry points and VK_KHR_swapchain in lock-step, otherwise any
 * vkGetPhysicalDeviceSurface*KHR query goes through a NULL dispatch slot and
 * crashes the application (e.g. "vulkaninfo --summary" under Wayland).
 *
 * WSI is consequently enabled by default.  Only an explicit
 * PANVK_KBASE_WSI_NATIVE=0 (without PANVK_KBASE_WSI_SW=1) withdraws it; the
 * instance extension table is adjusted accordingly in that case. */
enum panvk_kbase_wsi_mode {
   PANVK_KBASE_WSI_DISABLED, /* PANVK_KBASE_WSI_NATIVE=0, no PANVK_KBASE_WSI_SW=1 */
   PANVK_KBASE_WSI_SW,       /* PANVK_KBASE_WSI_SW=1: software presentation */
   PANVK_KBASE_WSI_NATIVE,   /* default / PANVK_KBASE_WSI_NATIVE=1: dma-heap export */
};

#ifdef HAVE_PAN_KMOD_KBASE
enum panvk_kbase_wsi_mode panvk_kbase_wsi_mode(void);
#else
static inline enum panvk_kbase_wsi_mode
panvk_kbase_wsi_mode(void)
{
   /* Without the kbase backend the question is moot; keep WSI on. */
   return PANVK_KBASE_WSI_NATIVE;
}
#endif

enum panvk_kbase_selection panvk_kbase_select_device(
   const char *path, const char *restriction, char selected[PANVK_KBASE_PATH_SIZE]);
VkResult panvk_kbase_open_device(const char *path,
                                 const struct pan_kmod_allocator *allocator,
                                 struct pan_kmod_dev **out);
VkResult panvk_kbase_enumerate_physical_device(struct panvk_instance *instance);
void panvk_kbase_physical_device_capabilities(struct vk_device_extension_table *extensions,
                                             struct vk_features *features);
void panvk_kbase_physical_device_setup(struct panvk_physical_device *device);
void panvk_kbase_physical_device_properties(struct vk_properties *properties);
bool panvk_kbase_tiler_heap_ops_enabled(void);
bool panvk_kbase_tiler_heap_ops_no_frag_enabled(void);
bool panvk_kbase_tiler_heap_ops_no_vt_end_enabled(void);
bool panvk_kbase_heap_vt_start_lead_enabled(void);
bool panvk_kbase_heap_vt_end_sync_enabled(void);
bool panvk_kbase_heap_buf_desc_enabled(void);
bool panvk_kbase_bc_emu_enabled(void);

#endif
