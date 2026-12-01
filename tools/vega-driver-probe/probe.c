/*
 * Independent, bounded Vulkan correctness probe for AMD legacy GPUs.
 * Uses one workgroup of 64 invocations and a 256-byte input/output.
 * The process exits on DEVICE_LOST or timeout; it does not retry.
 * SPDX-License-Identifier: MIT
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    unsigned width;
    int address;
    int narrow;
} Case;

static const Case cases[] = {
    {"descriptor-u32", 4, 0, 0},
    {"bda-u32", 4, 1, 0},
    {"bda-u16-typed", 2, 1, 1},
    {"bda-u16-u64", 2, 1, 1},
    {"bda-u16-word", 2, 1, 0},
    {"bda-u8-typed", 1, 1, 1},
    {"bda-u8-word", 1, 1, 0},
};

static void stop(const char *why, VkResult r) {
    fprintf(stderr, "ERROR: %s (VkResult=%d)\n", why, (int)r);
    fflush(stderr);
    ExitProcess(r == VK_ERROR_DEVICE_LOST ? 3 : r == VK_TIMEOUT ? 124 : 2);
}

#define VK_CHECK(call) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) stop(#call, r_); } while (0)

static int is_vega(const VkPhysicalDeviceProperties *p) {
    if (p->vendorID != 0x1002) return 0;
    switch (p->deviceID) {
    case 0x15dd: case 0x15d8: case 0x1636: case 0x1638:
    case 0x164c: case 0x15e7: return 1;
    default: return 0;
    }
}

typedef struct {
    VkBuffer buffer;
    VkDeviceMemory memory;
    uint8_t *map;
} Buffer;

static uint32_t memory_index(VkPhysicalDevice p, uint32_t allowed) {
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(p, &props);
    const VkMemoryPropertyFlags wanted =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t i=0; i<props.memoryTypeCount; ++i)
        if ((allowed & (1u<<i)) && (props.memoryTypes[i].propertyFlags & wanted)==wanted)
            return i;
    fprintf(stderr, "SKIP: no host-visible coherent memory type\n");
    ExitProcess(77);
    return 0;
}

static Buffer make_buffer(VkPhysicalDevice p, VkDevice d, int address) {
    Buffer b = {0};
    VkBufferCreateInfo bi = {
        .sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size=256,
        .usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
            (address ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0),
        .sharingMode=VK_SHARING_MODE_EXCLUSIVE,
    };
    VK_CHECK(vkCreateBuffer(d,&bi,NULL,&b.buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(d,b.buffer,&req);
    VkMemoryAllocateFlagsInfo flags={
        .sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,
        .flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT,
    };
    VkMemoryAllocateInfo ai={
        .sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .pNext=address ? &flags : NULL,
        .allocationSize=req.size,
        .memoryTypeIndex=memory_index(p,req.memoryTypeBits),
    };
    VK_CHECK(vkAllocateMemory(d,&ai,NULL,&b.memory));
    VK_CHECK(vkBindBufferMemory(d,b.buffer,b.memory,0));
    void *ptr=NULL;
    VK_CHECK(vkMapMemory(d,b.memory,0,256,0,&ptr));
    b.map=(uint8_t*)ptr;
    return b;
}

static void free_buffer(VkDevice d, Buffer *b) {
    vkUnmapMemory(d,b->memory);
    vkDestroyBuffer(d,b->buffer,NULL);
    vkFreeMemory(d,b->memory,NULL);
}

static uint32_t *load_spv(const char *name, size_t *len) {
    char path[128];
    snprintf(path,sizeof(path),"%s.spv",name);
    FILE *fp=fopen(path,"rb");
    if (!fp) { fprintf(stderr,"Missing %s (run from extracted probe directory)\n",path); ExitProcess(2); }
    if (fseek(fp,0,SEEK_END)) ExitProcess(2);
    long n=ftell(fp);
    if (n<20 || n>1024*1024 || n%4 || fseek(fp,0,SEEK_SET)) ExitProcess(2);
    uint32_t *words=(uint32_t*)malloc((size_t)n);
    if (!words || fread(words,1,(size_t)n,fp)!=(size_t)n) ExitProcess(2);
    fclose(fp);
    if (words[0]!=0x07230203u) ExitProcess(2);
    *len=(size_t)n;
    return words;
}

int main(int argc, char **argv) {
    const Case *test=NULL;
    if (argc==2) for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i)
        if (!strcmp(argv[1],cases[i].name)) test=&cases[i];
    if (!test) {
        fprintf(stderr,"Usage: %s CASE (run one case per process)\n",argv[0]);
        for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i) fprintf(stderr,"  %s\n",cases[i].name);
        return 2;
    }
    setvbuf(stdout,NULL,_IONBF,0);
    printf("CASE %s\n",test->name);
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName="Reims Vega driver probe",.apiVersion=VK_API_VERSION_1_2};
    VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance instance;
    VK_CHECK(vkCreateInstance(&ii,NULL,&instance));
    uint32_t count=0;
    VK_CHECK(vkEnumeratePhysicalDevices(instance,&count,NULL));
    if (!count) { puts("SKIP: no Vulkan devices"); return 77; }
    VkPhysicalDevice *all=calloc(count,sizeof(*all));
    if (!all) return 2;
    VK_CHECK(vkEnumeratePhysicalDevices(instance,&count,all));
    int selected=-1,score=-1;
    for (uint32_t i=0;i<count;++i) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(all[i],&p);
        printf("GPU %u: %04x:%04x %s API %u.%u.%u\n",i,p.vendorID,p.deviceID,p.deviceName,
            VK_API_VERSION_MAJOR(p.apiVersion),VK_API_VERSION_MINOR(p.apiVersion),VK_API_VERSION_PATCH(p.apiVersion));
        if (p.apiVersion < VK_API_VERSION_1_2) continue;
        int rank=is_vega(&p)?100:p.vendorID==0x1002?20:p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU?0:10;
        if (rank>score) { score=rank; selected=(int)i; }
    }
    if (selected<0) { puts("SKIP: Vulkan 1.2 GPU not available"); return 77; }
    VkPhysicalDevice p=all[selected]; free(all);
    VkPhysicalDeviceDriverProperties driver={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 props={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&driver};
    vkGetPhysicalDeviceProperties2(p,&props);
    printf("SELECTED %04x:%04x %s driver=%s info=%s version=%u\n",
        props.properties.vendorID,props.properties.deviceID,props.properties.deviceName,
        driver.driverName,driver.driverInfo,props.properties.driverVersion);
    VkPhysicalDeviceVulkan12Features q12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan11Features q11={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,.pNext=&q12};
    VkPhysicalDeviceFeatures2 q={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&q11};
    vkGetPhysicalDeviceFeatures2(p,&q);
    printf("FEATURES BDA=%u int64=%u int16=%u int8=%u storage16=%u storage8=%u\n",
        q12.bufferDeviceAddress,q.features.shaderInt64,q.features.shaderInt16,q12.shaderInt8,
        q11.storageBuffer16BitAccess,q12.storageBuffer8BitAccess);
    if ((test->address && (!q12.bufferDeviceAddress || !q.features.shaderInt64)) ||
        (test->narrow && test->width==2 && (!q11.storageBuffer16BitAccess || !q.features.shaderInt16)) ||
        (test->narrow && test->width==1 && (!q12.storageBuffer8BitAccess || !q12.shaderInt8))) {
        puts("SKIP: feature not supported"); return 77;
    }
    uint32_t nq=0;
    vkGetPhysicalDeviceQueueFamilyProperties(p,&nq,NULL);
    VkQueueFamilyProperties *families=calloc(nq,sizeof(*families));
    if (!families) return 2;
    vkGetPhysicalDeviceQueueFamilyProperties(p,&nq,families);
    int family=-1;
    for (uint32_t i=0;i<nq;++i) {
        if (!families[i].queueCount || !(families[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) continue;
        if (family<0) family=(int)i;
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {family=(int)i;break;}
    }
    free(families);
    if (family<0) {puts("SKIP: no compute queue");return 77;}
    float priority=1.0f;
    VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex=(uint32_t)family,.queueCount=1,.pQueuePriorities=&priority};
    VkPhysicalDeviceVulkan12Features e12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .bufferDeviceAddress=test->address,.shaderInt8=test->narrow && test->width==1,
        .storageBuffer8BitAccess=test->narrow && test->width==1};
    VkPhysicalDeviceVulkan11Features e11={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
        .pNext=&e12,.storageBuffer16BitAccess=test->narrow && test->width==2};
    VkPhysicalDeviceFeatures features={.shaderInt64=test->address,.shaderInt16=test->narrow && test->width==2};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&e11,
        .queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&features};
    VkDevice device;
    VK_CHECK(vkCreateDevice(p,&di,NULL,&device));
    VkQueue queue;vkGetDeviceQueue(device,(uint32_t)family,0,&queue);
    Buffer input=make_buffer(p,device,test->address),output=make_buffer(p,device,0);
    for (uint32_t i=0;i<256;++i) input.map[i]=(uint8_t)(i%251+1);
    memset(output.map,0xA5,256);
    VkDeviceAddress addr=0;
    if (test->address) {
        VkBufferDeviceAddressInfo ai={.sType=VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,.buffer=input.buffer};
        addr=vkGetBufferDeviceAddress(device,&ai);
        if (!addr) stop("buffer device address is zero",VK_ERROR_UNKNOWN);
    }
    VkDescriptorSetLayoutBinding bindings[2]={
        {.binding=0,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT},
        {.binding=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT},
    };
    VkDescriptorSetLayoutCreateInfo sli={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount=2,.pBindings=bindings};
    VkDescriptorSetLayout sl;VK_CHECK(vkCreateDescriptorSetLayout(device,&sli,NULL,&sl));
    VkDescriptorPoolSize pool_size={.type=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=2};
    VkDescriptorPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets=1,.poolSizeCount=1,.pPoolSizes=&pool_size};
    VkDescriptorPool pool;VK_CHECK(vkCreateDescriptorPool(device,&pi,NULL,&pool));
    VkDescriptorSetAllocateInfo dai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&sl};
    VkDescriptorSet set;VK_CHECK(vkAllocateDescriptorSets(device,&dai,&set));
    VkDescriptorBufferInfo db[2]={{.buffer=output.buffer,.range=256},{.buffer=input.buffer,.range=256}};
    VkWriteDescriptorSet writes[2]={
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=0,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&db[0]},
        {.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=set,.dstBinding=1,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&db[1]},
    };
    vkUpdateDescriptorSets(device,2,writes,0,NULL);
    VkPushConstantRange push={.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT,.offset=0,.size=8};
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount=1,.pSetLayouts=&sl,.pushConstantRangeCount=1,.pPushConstantRanges=&push};
    VkPipelineLayout layout;VK_CHECK(vkCreatePipelineLayout(device,&pli,NULL,&layout));
    size_t len;uint32_t *spv=load_spv(test->name,&len);
    VkShaderModuleCreateInfo smi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=len,.pCode=spv};
    VkShaderModule module;VK_CHECK(vkCreateShaderModule(device,&smi,NULL,&module));free(spv);
    VkComputePipelineCreateInfo ci={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.layout=layout,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=module,.pName="main"}};
    VkPipeline pipeline;puts("Creating pipeline");
    VK_CHECK(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&ci,NULL,&pipeline));
    VkCommandPoolCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=(uint32_t)family};
    VkCommandPool commands;VK_CHECK(vkCreateCommandPool(device,&cpi,NULL,&commands));
    VkCommandBufferAllocateInfo cai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool=commands,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    VkCommandBuffer cb;VK_CHECK(vkAllocateCommandBuffers(device,&cai,&cb));
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    VK_CHECK(vkBeginCommandBuffer(cb,&begin));
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,NULL,0,NULL);
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,NULL);
    vkCmdPushConstants(cb,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,8,&addr);
    vkCmdDispatch(cb,1,1,1);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,NULL,0,NULL);
    VK_CHECK(vkEndCommandBuffer(cb));
    VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence;VK_CHECK(vkCreateFence(device,&fi,NULL,&fence));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    puts("Submitting 64 invocations");
    VK_CHECK(vkQueueSubmit(queue,1,&si,fence));
    VK_CHECK(vkWaitForFences(device,1,&fence,VK_TRUE,10000000000ull));
    unsigned wrong=0,zeros=0,unchanged=0;
    for (unsigned i=0;i<64;++i) {
        uint32_t want=0,got=0;
        for (unsigned j=0;j<test->width;++j) want|=(uint32_t)input.map[i*test->width+j]<<(j*8);
        memcpy(&got,output.map+4*i,4);
        zeros += got==0; unchanged += got==0xA5A5A5A5u;
        if (got!=want) { if (wrong<8) printf("mismatch[%u] expected=%08x actual=%08x\n",i,want,got);++wrong; }
    }
    printf("RESULT %s wrong=%u/64 zero=%u unchanged=%u\n",wrong?"FAIL":"PASS",wrong,zeros,unchanged);
    vkDestroyFence(device,fence,NULL);
    vkDestroyCommandPool(device,commands,NULL);
    vkDestroyPipeline(device,pipeline,NULL);
    vkDestroyShaderModule(device,module,NULL);
    vkDestroyPipelineLayout(device,layout,NULL);
    vkDestroyDescriptorPool(device,pool,NULL);
    vkDestroyDescriptorSetLayout(device,sl,NULL);
    free_buffer(device,&input);free_buffer(device,&output);
    vkDestroyDevice(device,NULL);vkDestroyInstance(instance,NULL);
    return wrong?1:0;
}
