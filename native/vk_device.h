// SPDX-License-Identifier: GPL-3.0-or-later
#include "vk-guest.c"
#include "vk-bridge-guest.c"
static int vkready;
ECL_EXPORT int SetVulkanBridge(uint64_t callback){
    return vkready=chimera_vk_install((chimera_vk_bridge_fn)callback);
}
