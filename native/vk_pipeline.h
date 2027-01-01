// SPDX-License-Identifier: GPL-3.0-or-later
#include "vk_device.h"
#include "mesh_spv.h"
#define V(fn) vkb_w_vk##fn
#define CHECK(x) do{if((x)!=VK_SUCCESS)return 0;}while(0)
static struct {
    uint64_t ready;
    VkDevice dev;
    VkQueue queue;
    VkDeviceMemory mem;
    VkDescriptorSet set;
    VkPipelineLayout layout;
    VkPipeline pipe;
    VkCommandBuffer cmd;
    VkFence fence;
} vg;
void *memset(void *p,int v,size_t n){for(size_t i=0;i<n;i++)((uint8_t*)p)[i]=v;return p;}
void *memcpy(void *p,const void *s,size_t n){
    void *out=p;
    __asm__ volatile("rep movsb":"+D"(p),"+S"(s),"+c"(n)::"memory");
    return out;
}
// The host destroys Vulkan objects on every restore. The context ID is
// process-specific and must not become part of the machine snapshot.
ECL_EXPORT void StateLoaded(void){vg.ready=0;}
static int vk_open(void){

    if(vg.ready)return 1;
    chimera_vk_forget_mappings();
    memset(&vg,0,sizeof vg);
    VkInstance instance;
    VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    CHECK(V(CreateInstance)(&ci,0,&instance));
    uint32_t n=1;
    VkPhysicalDevice pd;
    CHECK(V(EnumeratePhysicalDevices)(instance,&n,&pd));
    if(!n)return 0;
    VkQueueFamilyProperties fam[32];n=32;
    V(GetPhysicalDeviceQueueFamilyProperties)(pd,&n,fam);
    unsigned i=0;while(i<n && !(fam[i].queueFlags&VK_QUEUE_COMPUTE_BIT))i++;
    if(i==n)return 0;
    float priority=1;
    VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=i,.queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    CHECK(V(CreateDevice)(pd,&di,0,&vg.dev));
    VkDevice d=vg.dev;
    V(GetDeviceQueue)(d,i,0,&vg.queue);
    VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    CHECK(V(CreateFence)(d,&fi,0,&vg.fence));
    VkCommandPool pool;
    VkCommandPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=i,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
    CHECK(V(CreateCommandPool)(d,&pi,0,&pool));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};
    CHECK(V(AllocateCommandBuffers)(d,&ca,&vg.cmd));
    VkBuffer buf;
    VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=VK_BYTES,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    CHECK(V(CreateBuffer)(d,&bi,0,&buf));
    VkMemoryRequirements req;V(GetBufferMemoryRequirements)(d,buf,&req);
    VkPhysicalDeviceMemoryProperties mp;V(GetPhysicalDeviceMemoryProperties)(pd,&mp);
    unsigned idx=32;
    for(i=0;i<mp.memoryTypeCount;i++){
        unsigned flags=mp.memoryTypes[i].propertyFlags;
        if((req.memoryTypeBits&(1u<<i)) && (flags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)){
            idx=i;if(flags&VK_MEMORY_PROPERTY_HOST_CACHED_BIT)break;
        }
    }
    if(idx==32 || req.size!=VK_BYTES)return 0;
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=idx};
    CHECK(V(AllocateMemory)(d,&ai,0,&vg.mem));
    CHECK(V(BindBufferMemory)(d,buf,vg.mem,0));
    void *ptr;
    CHECK(vkb_g_vkMapMemory(d,vg.mem,0,VK_BYTES,0,&ptr));
    if(ptr!=mapped)return 0;
    VkDescriptorSetLayoutBinding binding={0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,0};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&binding};
    VkDescriptorSetLayout sl;
    CHECK(V(CreateDescriptorSetLayout)(d,&li,0,&sl));
    VkDescriptorPoolSize sz={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};
    VkDescriptorPoolCreateInfo dp={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&sz};
    VkDescriptorPool pool2;
    CHECK(V(CreateDescriptorPool)(d,&dp,0,&pool2));
    VkDescriptorSetAllocateInfo da={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool2,.descriptorSetCount=1,.pSetLayouts=&sl};
    CHECK(V(AllocateDescriptorSets)(d,&da,&vg.set));
    VkDescriptorBufferInfo db={buf,0,VK_BYTES};
    VkWriteDescriptorSet wr={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=vg.set,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&db};
    V(UpdateDescriptorSets)(d,1,&wr,0,0);
    VkPipelineLayoutCreateInfo pl={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl};
    CHECK(V(CreatePipelineLayout)(d,&pl,0,&vg.layout));
    VkShaderModuleCreateInfo mi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sizeof mesh_spv,.pCode=mesh_spv};
    VkShaderModule module;
    CHECK(V(CreateShaderModule)(d,&mi,0,&module));
    VkComputePipelineCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.layout=vg.layout,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=module,.pName="main"}};
    CHECK(V(CreateComputePipelines)(d,0,1,&cp,0,&vg.pipe));
    vg.ready=1;
    return 1;
}
static int vk_submit(unsigned size,unsigned width,unsigned height,int compact){
    VkMappedMemoryRange range={.sType=VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,.memory=vg.mem,.size=(size+4095u)&~4095u};
    if(compact){range.offset=sizeof edram;range.size-=range.offset;}
    CHECK(V(FlushMappedMemoryRanges)(vg.dev,1,&range));
    VkCommandBuffer cmd=vg.cmd;
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CHECK(V(BeginCommandBuffer)(cmd,&begin));
    V(CmdBindPipeline)(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,vg.pipe);
    V(CmdBindDescriptorSets)(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,vg.layout,0,1,&vg.set,0,0);
    V(CmdDispatch)(cmd,width,height,1);
    VkMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    V(CmdPipelineBarrier)(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,0,0,0);
    CHECK(V(EndCommandBuffer)(cmd));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    CHECK(V(QueueSubmit)(vg.queue,1,&si,vg.fence));
    return 1;
}
static int vk_read(unsigned bytes){
    CHECK(V(WaitForFences)(vg.dev,1,&vg.fence,VK_TRUE,UINT64_MAX));
    CHECK(V(ResetFences)(vg.dev,1,&vg.fence));
    VkMappedMemoryRange range={.sType=VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,.memory=vg.mem,.size=bytes};
    CHECK(V(InvalidateMappedMemoryRanges)(vg.dev,1,&range));
    return 1;
}
#undef V
#undef CHECK
