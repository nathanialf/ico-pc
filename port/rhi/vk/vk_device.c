/* vk_device.c: instance, physical device selection, logical device, limits,
 * validation layers and the handle pools of the Vulkan backend. */
#include "vk_internal.h"
#include "rhi_vk.h"
#include "../rhi_backend.h"
#include "../rhi_adapter.h"
#include "../rhi_driver_version.h"
#include "../rhi_pass_row.h"
#include "../rhi_pass_crumb.h"
#include "../rhi_tile_rule.h"
#include "../rhi_bind_cache.h"
#include "../rhi_subpass_verdict.h"
#include "../rhi_start_note.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN

#include <windows.h>

#else

#include <time.h>

#endif
#ifdef ICO_RHI_HAVE_SDL

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#endif

VkrState g_vkr;

uint64_t vkr_now_ns(void)
{
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
#endif
}

bool vkr_check(VkResult r, const char *what, const char *file, int line)
{
    if (r == VK_SUCCESS) {
        return true;
    }
    fprintf(stderr, "rhi_vk: %s failed (VkResult %d) at %s:%d\n", what, (int)r, file, line);
    bool was = false;
    if (r == VK_ERROR_DEVICE_LOST &&
        __atomic_compare_exchange_n(&g_vkr.deviceLost, &was, true, false, __ATOMIC_ACQ_REL,
                                    __ATOMIC_ACQUIRE)) {
        /* rhi_device_lost reads it on any thread (the window's and its render
           thread's); the first of the recording thread and the submit thread
           to find the loss (they may run at once, vk_cmd.c "Frame slots")
           writes the report */
        g_vkr.lostNs = vkr_now_ns();
        fprintf(stderr, "rhi_vk: device lost\n");
        vkr_lost_report();
    }
    return false;
}

/* a switch from the environment (ico-pc.ini's [dev] keys arrive there,
 * port/platform/host_config.c ico_ini_export): on for 1, true, on, yes */
static bool vkr_env_on(const char *name)
{
    const char *v = getenv(name);
    return v && (strcmp(v, "1") == 0 || strcmp(v, "true") == 0 || strcmp(v, "on") == 0 ||
                 strcmp(v, "yes") == 0);
}

/* the environment's word on a switch: 1 on, 0 off (0, false, off, no), -1
 * when it is unset or says neither */
static int vkr_env_switch(const char *name)
{
    const char *v = getenv(name);
    if (!v) {
        return -1;
    }
    if (vkr_env_on(name)) {
        return 1;
    }
    return strcmp(v, "0") == 0 || strcmp(v, "false") == 0 || strcmp(v, "off") == 0 ||
                   strcmp(v, "no") == 0
               ? 0
               : -1;
}

static void vkr_tile_rule_apply(void); /* the barrier scopes and the wait, below */
static void vkr_budget_line(void);     /* VK_EXT_memory_budget's line, below */
static bool vkr_loader_custom(void);   /* a driver the program loaded, below */

/* ------------------------------------------------------------ device loss
 * The report vkr_check prints once, at the first VK_ERROR_DEVICE_LOST
 * (docs/port/RHI.md, "Device loss"): the last submissions with the frames
 * they carried and whether the GPU finished them, the driver's fault report
 * (VK_EXT_device_fault: the faulting addresses, each matched to a resource
 * through the allocation table, vk_resource.c), and the checkpoints the GPU
 * reached (VK_NV_device_diagnostic_checkpoints, under gpu_checkpoints).
 * The renderer's pass ring follows from the window (port/render
 * rd_passring.h, port/platform/window_host.c device_lost_quit). */
static const char *vkr_fault_type_name(VkDeviceFaultAddressTypeEXT t)
{
    switch (t) {
    case VK_DEVICE_FAULT_ADDRESS_TYPE_NONE_EXT:
        return "none";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT:
        return "invalid read";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_WRITE_INVALID_EXT:
        return "invalid write";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_EXECUTE_INVALID_EXT:
        return "invalid execute";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_UNKNOWN_EXT:
        return "instruction pointer (unknown)";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_INVALID_EXT:
        return "instruction pointer (invalid)";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_FAULT_EXT:
        return "instruction pointer (fault)";
    default:
        return "unknown type";
    }
}

static const char *vkr_stage_name(VkPipelineStageFlagBits s)
{
    switch (s) {
    case VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:
        return "top of pipe (started)";
    case VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT:
        return "bottom of pipe (finished)";
    default:
        return "another stage";
    }
}

static void vkr_report_submits(void)
{
    uint64_t reached = 0;
    const bool known = vkr_sync_reached(&reached);
    const uint32_t n =
        g_vkr.submitCount < VKR_SUBMIT_HISTORY ? g_vkr.submitCount : VKR_SUBMIT_HISTORY;
    VKR_LOG("loss report: the last %u submissions (sync %s; the GPU reached %s%llu%s):", n,
            vkr_sync_name(), known ? "" : "unknown, ", (unsigned long long)(known ? reached : 0ull),
            g_vkr.lostWaitValue ? "" : "; no wait failed");
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t i = (g_vkr.submitCount - n + k) % VKR_SUBMIT_HISTORY;
        const uint64_t v = g_vkr.submits[i].value;
        VKR_LOG("  submission %llu: replay %u, frame %u, %u command list%s%s, %s%s",
                (unsigned long long)v, g_vkr.submits[i].replay, g_vkr.submits[i].frame,
                g_vkr.submits[i].lists, g_vkr.submits[i].lists == 1 ? "" : "s",
                g_vkr.submits[i].present ? " + the present signal" : "",
                !known         ? "state unknown"
                : v <= reached ? "finished"
                               : "not finished",
                v == g_vkr.lostWaitValue ? " (the wait that failed)" : "");
    }
}

static void vkr_report_fault(void)
{
    if (!g_vkr.deviceFault || !g_vkr.getFaultInfo) {
        VKR_LOG("loss report: no fault report (VK_EXT_device_fault not offered by the driver)");
        return;
    }
    VkDeviceFaultCountsEXT counts = {.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
    VkResult r = g_vkr.getFaultInfo(g_vkr.device, &counts, NULL);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) {
        VKR_LOG("loss report: vkGetDeviceFaultInfoEXT (counts) returned %d", (int)r);
        return;
    }
    VkDeviceFaultAddressInfoEXT *addr =
        calloc(counts.addressInfoCount ? counts.addressInfoCount : 1, sizeof(*addr));
    VkDeviceFaultVendorInfoEXT *vend =
        calloc(counts.vendorInfoCount ? counts.vendorInfoCount : 1, sizeof(*vend));
    if (!addr || !vend) {
        free(addr);
        free(vend);
        return;
    }
    counts.vendorBinarySize = 0; /* the vendor binary is not asked for */
    VkDeviceFaultInfoEXT info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT,
        .pAddressInfos = addr,
        .pVendorInfos = vend,
    };
    r = g_vkr.getFaultInfo(g_vkr.device, &counts, &info);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) {
        VKR_LOG("loss report: vkGetDeviceFaultInfoEXT returned %d", (int)r);
    } else {
        info.description[VK_MAX_DESCRIPTION_SIZE - 1] = '\0';
        VKR_LOG("loss report: the driver's fault report: \"%s\", %u address%s, %u vendor "
                "entr%s",
                info.description, counts.addressInfoCount, counts.addressInfoCount == 1 ? "" : "es",
                counts.vendorInfoCount, counts.vendorInfoCount == 1 ? "y" : "ies");
        for (uint32_t i = 0; i < counts.addressInfoCount; i++) {
            const uint64_t a = addr[i].reportedAddress;
            const uint64_t prec = addr[i].addressPrecision ? addr[i].addressPrecision : 1;
            VKR_LOG("  %s at 0x%016llx (precision %llu bytes: 0x%016llx..0x%016llx)",
                    vkr_fault_type_name(addr[i].addressType), (unsigned long long)a,
                    (unsigned long long)prec, (unsigned long long)(a & ~(prec - 1)),
                    (unsigned long long)((a & ~(prec - 1)) + prec - 1));
            if (addr[i].addressType != VK_DEVICE_FAULT_ADDRESS_TYPE_NONE_EXT) {
                vkr_alloc_nearest(a & ~(prec - 1));
            }
        }
        for (uint32_t i = 0; i < counts.vendorInfoCount; i++) {
            vend[i].description[VK_MAX_DESCRIPTION_SIZE - 1] = '\0';
            VKR_LOG("  vendor: \"%s\" code 0x%llx data 0x%llx", vend[i].description,
                    (unsigned long long)vend[i].vendorFaultCode,
                    (unsigned long long)vend[i].vendorFaultData);
        }
    }
    free(addr);
    free(vend);
}

static void vkr_report_checkpoints(void)
{
    if (!g_vkr.checkpoints || !g_vkr.getCheckpointData) {
        VKR_LOG("loss report: no checkpoints (gpu_checkpoints = true in ico-pc.ini turns them on "
                "where the driver offers them)");
        return;
    }
    uint32_t n = 0;
    g_vkr.getCheckpointData(g_vkr.queue, &n, NULL);
    VkCheckpointDataNV *cp = calloc(n ? n : 1, sizeof(*cp));
    if (!cp) {
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        cp[i].sType = VK_STRUCTURE_TYPE_CHECKPOINT_DATA_NV;
    }
    g_vkr.getCheckpointData(g_vkr.queue, &n, cp);
    VKR_LOG("loss report: %u checkpoint%s reached (markers are pass numbers of the pass ring "
            "below)",
            n, n == 1 ? "" : "s");
    for (uint32_t i = 0; i < n; i++) {
        VKR_LOG("  %s: pass #%llu", vkr_stage_name(cp[i].stage),
                (unsigned long long)(uintptr_t)cp[i].pCheckpointMarker);
    }
    free(cp);
}

void vkr_lost_report(void)
{
    if (g_vkr.lostReported || !g_vkr.device) {
        return;
    }
    g_vkr.lostReported = true;
    vkr_report_submits();
    vkr_report_fault();
    vkr_report_checkpoints();
    fflush(stderr);
}

/* VK_EXT_device_address_binding_report: each buffer's and image's GPU
 * address range into the allocation table (vk_resource.c vkr_alloc_bound) */
static VKAPI_ATTR VkBool32 VKAPI_CALL vkr_bind_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT types,
    const VkDebugUtilsMessengerCallbackDataEXT *data, void *user)
{
    (void)severity;
    (void)user;
    if (!(types & VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT) || !data ||
        data->objectCount == 0) {
        return VK_FALSE;
    }
    for (const VkBaseInStructure *p = data->pNext; p; p = p->pNext) {
        if (p->sType == VK_STRUCTURE_TYPE_DEVICE_ADDRESS_BINDING_CALLBACK_DATA_EXT) {
            const VkDeviceAddressBindingCallbackDataEXT *b =
                (const VkDeviceAddressBindingCallbackDataEXT *)p;
            vkr_alloc_bound(data->pObjects[0].objectHandle, b->baseAddress, b->size,
                            b->bindingType == VK_DEVICE_ADDRESS_BINDING_TYPE_BIND_EXT);
        }
    }
    return VK_FALSE;
}

/* ------------------------------------------------------------ handle pools */
bool vkr_pool_init(VkrPool *p, const char *name, uint32_t cap, uint32_t elemSize)
{
    memset(p, 0, sizeof(*p));
    p->name = name;
    p->cap = cap;
    p->elemSize = elemSize;
    p->data = calloc(cap, elemSize);
    p->gen = calloc(cap, sizeof(uint16_t));
    p->live = calloc(cap, 1);
    p->freeList = calloc(cap, sizeof(uint32_t));
    return p->data && p->gen && p->live && p->freeList;
}

void vkr_pool_free(VkrPool *p)
{
    free(p->data);
    free(p->gen);
    free(p->live);
    free(p->freeList);
    memset(p, 0, sizeof(*p));
}

uint32_t vkr_pool_alloc(VkrPool *p, void **out)
{
    uint32_t idx;
    if (p->freeCount > 0) {
        idx = p->freeList[--p->freeCount];
    } else if (p->next < p->cap) {
        idx = p->next++;
    } else {
        /* the first 8 then every 100th (a pool that stays full is asked on
           every draw of a key it refused); the 10 s summary has the count */
        p->full++;
        if (p->full <= 8u || p->full % 100u == 0u) {
            VKR_LOG("%s pool full (%u); %llu refused so far%s", p->name, p->cap,
                    (unsigned long long)p->full,
                    p->full == 8u ? "; from here every 100th is written" : "");
        }
        return 0;
    }
    p->live[idx] = 1;
    void *e = p->data + (size_t)idx * p->elemSize;
    memset(e, 0, p->elemSize);
    if (out) {
        *out = e;
    }
    return ((uint32_t)(p->gen[idx] & VKR_GEN_MASK) << VKR_GEN_SHIFT) | (idx + 1u);
}

void *vkr_pool_get(const VkrPool *p, uint32_t id)
{
    uint32_t idx = (id & VKR_INDEX_MASK);
    if (idx == 0 || idx > p->cap) {
        return NULL;
    }
    idx -= 1u;
    if (!p->live[idx] || (p->gen[idx] & VKR_GEN_MASK) != (id >> VKR_GEN_SHIFT)) {
        return NULL;
    }
    return p->data + (size_t)idx * p->elemSize;
}

void vkr_pool_release(VkrPool *p, uint32_t id)
{
    if (!vkr_pool_get(p, id)) {
        return;
    }
    uint32_t idx = (id & VKR_INDEX_MASK) - 1u;
    p->live[idx] = 0;
    p->gen[idx] = (uint16_t)((p->gen[idx] + 1u) & VKR_GEN_MASK);
    p->freeList[p->freeCount++] = idx;
}

/* ------------------------------------------------------- debug messenger */
static VKAPI_ATTR VkBool32 VKAPI_CALL vkr_debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT types,
    const VkDebugUtilsMessengerCallbackDataEXT *data, void *user)
{
    (void)types;
    (void)user;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        g_vkr.validationErrors++;
        fprintf(stderr, "rhi_vk validation error: %s\n", data->pMessage);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        fprintf(stderr, "rhi_vk validation warning: %s\n", data->pMessage);
    }
    return VK_FALSE;
}

const char *vkr_test_last_limit(void)
{
    return g_vkr.lastLimit;
}

uint32_t vkr_test_limit(const char *name)
{
    const VkPhysicalDeviceLimits *l = &g_vkr.props.limits;
    if (!name) {
        return 0;
    }
    if (strcmp(name, "maxBoundDescriptorSets") == 0) {
        return l->maxBoundDescriptorSets;
    }
    if (strcmp(name, "maxPerStageDescriptorSampledImages") == 0) {
        return l->maxPerStageDescriptorSampledImages;
    }
    if (strcmp(name, "maxMemoryAllocationCount") == 0) {
        return l->maxMemoryAllocationCount;
    }
    if (strcmp(name, "maxSamplerAllocationCount") == 0) {
        return l->maxSamplerAllocationCount;
    }
    if (strcmp(name, "minStorageBufferOffsetAlignment") == 0) {
        return (uint32_t)l->minStorageBufferOffsetAlignment;
    }
    if (strcmp(name, "maxPushConstantsSize") == 0) {
        return l->maxPushConstantsSize;
    }
    return 0;
}

uint32_t rhi_vk_validation_error_count(void)
{
    return g_vkr.validationErrors;
}

/* ---------------------------------------------------------------- instance */
static bool vkr_has_layer(const char *name)
{
    uint32_t n = 0;
    vkEnumerateInstanceLayerProperties(&n, NULL);
    VkLayerProperties *props = calloc(n ? n : 1, sizeof(*props));
    bool found = false;
    if (props && vkEnumerateInstanceLayerProperties(&n, props) == VK_SUCCESS) {
        for (uint32_t i = 0; i < n && !found; i++) {
            found = strcmp(props[i].layerName, name) == 0;
        }
    }
    free(props);
    return found;
}

/* the injector and the overlay among the instance layers (rhi.h
 * rhi_injector_name), found once after volk is up; kept out of g_vkr so
 * rhi_init's reset leaves them to this scan */
static const char *s_vkrInjector, *s_vkrOverlay;

static const char *vkr_env(const char *name)
{
    return getenv(name);
}

static void vkr_scan_injectors(void)
{
    s_vkrInjector = s_vkrOverlay = NULL;
    uint32_t n = 0;
    vkEnumerateInstanceLayerProperties(&n, NULL);
    VkLayerProperties *props = calloc(n ? n : 1, sizeof(*props));
    if (props && vkEnumerateInstanceLayerProperties(&n, props) == VK_SUCCESS) {
        for (uint32_t i = 0; i < n; i++) {
            const char *l = props[i].layerName;
            if (!rhi_layer_switched_on(l, vkr_env)) {
                continue;
            }
            if (!s_vkrInjector) {
                s_vkrInjector = rhi_injector_from_layer_name(l);
            }
            if (!s_vkrOverlay) {
                s_vkrOverlay = rhi_overlay_from_layer_name(l);
            }
        }
    }
    free(props);
}

const char *rhi_injector_name(void)
{
    return s_vkrInjector;
}

const char *rhi_overlay_name(void)
{
    return s_vkrOverlay;
}

static bool vkr_has_instance_ext(const char *name)
{
    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(NULL, &n, NULL);
    VkExtensionProperties *props = calloc(n ? n : 1, sizeof(*props));
    bool found = false;
    if (props && vkEnumerateInstanceExtensionProperties(NULL, &n, props) == VK_SUCCESS) {
        for (uint32_t i = 0; i < n && !found; i++) {
            found = strcmp(props[i].extensionName, name) == 0;
        }
    }
    free(props);
    return found;
}

/* The instance's API version (vkr_create_instance): the loader's at most
 * 1.3 (linked straight to MoltenVK there is no loader above the driver, so
 * that is the driver's; 1.0 on a Vulkan 1.0 loader, issue 158), 1.1 under
 * ICO_VK_FAKE_API=1.1 and 1.1ext, 1.0 under ICO_VK_FAKE_API=1.0 */
static uint32_t s_instanceApi = VK_API_VERSION_1_3;

/* The version a device of this API version is used at: no more than the
 * instance's.  An instance at 1.3 leaves a newer device its own version
 * outside MoltenVK (VkPhysicalDeviceVulkan14Features.dynamicRenderingLocalRead,
 * vkr_create_device, and the device line, as before Vulkan 1.1 devices
 * were taken) */
static uint32_t vkr_effective_api(uint32_t deviceApi)
{
#ifndef ICO_RHI_MOLTENVK
    if (s_instanceApi >= VK_API_VERSION_1_3) {
        return deviceApi;
    }
#endif
    return deviceApi < s_instanceApi ? deviceApi : s_instanceApi;
}

/* Whether a device of this API version takes the Vulkan 1.3 core paths
 * (dynamic rendering, VkPhysicalDeviceVulkan13Features): its version as
 * used (vkr_effective_api) */
static bool vkr_core13(uint32_t deviceApi)
{
    return vkr_effective_api(deviceApi) >= VK_API_VERSION_1_3;
}

/* VK_EXT_debug_utils is enabled on the instance (validation, or
 * gpu_checkpoints for the address binding report) */
static bool s_debugUtilsExt;

/* VK_KHR_get_physical_device_properties2 on a Vulkan 1.0 loader (issue 158:
 * Android 8's loader has no vkEnumerateInstanceVersion): required there and
 * enabled on the instance; its two queries, found through the instance
 * (NULL when the extension is not enabled: a 1.1 or later instance) */
static PFN_vkGetPhysicalDeviceFeatures2KHR s_features2Khr;

static PFN_vkGetPhysicalDeviceProperties2KHR s_props2Khr;

/* Whether the core Vulkan 1.1 queries (vkGetPhysicalDeviceFeatures2,
 * vkGetPhysicalDeviceProperties2) may be used on this device: at the
 * version it is used at (vkr_effective_api) 1.1 or later, and found */
static bool vkr_props2_core(VkPhysicalDevice pd)
{
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(pd, &p);
    return vkr_effective_api(p.apiVersion) >= VK_API_VERSION_1_1 &&
           VKR_FUNCTION_AVAILABLE(vkGetPhysicalDeviceFeatures2) &&
           VKR_FUNCTION_AVAILABLE(vkGetPhysicalDeviceProperties2);
}

/* Whether the extended queries (a structure chain on the features or the
 * properties) reach this device: the core ones, or the KHR ones of a 1.0
 * loader.  Without them (a Vulkan 1.0 device on a 1.1 or later loader)
 * every extension whose features are queried is taken as absent, and the
 * device is created without VkPhysicalDeviceFeatures2 (vkr_create_device) */
static bool vkr_has_props2(VkPhysicalDevice pd)
{
    return vkr_props2_core(pd) || (s_features2Khr != NULL && s_props2Khr != NULL);
}

#ifndef ICO_RHI_MOLTENVK

/* ICO_VK_FAKE_API=1.0: the core Vulkan 1.1 entry points volk loaded,
 * cleared, as a Vulkan 1.0 loader and driver have none (the system's loader
 * still hands out the instance-level ones for an instance created at 1.0).
 * A core 1.1 call the port makes without its guard then stops the test at
 * a NULL call instead of passing on lavapipe and failing on the phone.
 * device: the device-level ones (after volkLoadDevice), else the instance's */
static void vkr_fake_10_entry_points(bool device)
{
    if (!device) {
        vkEnumeratePhysicalDeviceGroups = NULL;
        vkGetPhysicalDeviceExternalBufferProperties = NULL;
        vkGetPhysicalDeviceExternalFenceProperties = NULL;
        vkGetPhysicalDeviceExternalSemaphoreProperties = NULL;
        vkGetPhysicalDeviceFeatures2 = NULL;
        vkGetPhysicalDeviceFormatProperties2 = NULL;
        vkGetPhysicalDeviceImageFormatProperties2 = NULL;
        vkGetPhysicalDeviceMemoryProperties2 = NULL;
        vkGetPhysicalDeviceProperties2 = NULL;
        vkGetPhysicalDeviceQueueFamilyProperties2 = NULL;
        vkGetPhysicalDeviceSparseImageFormatProperties2 = NULL;
        return;
    }
    vkBindBufferMemory2 = NULL;
    vkBindImageMemory2 = NULL;
    vkCmdDispatchBase = NULL;
    vkCmdSetDeviceMask = NULL;
    vkCreateDescriptorUpdateTemplate = NULL;
    vkCreateSamplerYcbcrConversion = NULL;
    vkDestroyDescriptorUpdateTemplate = NULL;
    vkDestroySamplerYcbcrConversion = NULL;
    vkGetBufferMemoryRequirements2 = NULL;
    vkGetDescriptorSetLayoutSupport = NULL;
    vkGetDeviceGroupPeerMemoryFeatures = NULL;
    vkGetDeviceQueue2 = NULL;
    vkGetImageMemoryRequirements2 = NULL;
    vkGetImageSparseMemoryRequirements2 = NULL;
    vkTrimCommandPool = NULL;
    vkUpdateDescriptorSetWithTemplate = NULL;
}

#endif

/* vkGetPhysicalDeviceFeatures2 by the core or the KHR entry point; with
 * neither, the core features alone and the chain left as it was set up
 * (each feature off).  Returns whether the chain was filled. */
static bool vkr_features2(VkPhysicalDevice pd, VkPhysicalDeviceFeatures2 *f2)
{
    if (vkr_props2_core(pd)) {
        vkGetPhysicalDeviceFeatures2(pd, f2);
        return true;
    }
    if (s_features2Khr != NULL) {
        s_features2Khr(pd, f2);
        return true;
    }
    vkGetPhysicalDeviceFeatures(pd, &f2->features);
    return false;
}

/* vkGetPhysicalDeviceProperties2 likewise; with neither entry point the
 * core properties alone, the chain left as it was set up */
static bool vkr_props2(VkPhysicalDevice pd, VkPhysicalDeviceProperties2 *p2)
{
    if (vkr_props2_core(pd)) {
        vkGetPhysicalDeviceProperties2(pd, p2);
        return true;
    }
    if (s_props2Khr != NULL) {
        s_props2Khr(pd, p2);
        return true;
    }
    vkGetPhysicalDeviceProperties(pd, &p2->properties);
    return false;
}

static bool vkr_create_instance(const RhiDeviceDesc *desc)
{
    const char *exts[16];
    uint32_t extCount = 0;
    VkInstanceCreateFlags flags = 0;
    const char *layers[1];
    uint32_t layerCount = 0;

    if (desc->sdlWindow) {
#ifdef ICO_RHI_HAVE_SDL
        Uint32 n = 0;
        const char *const *sdlExts = SDL_Vulkan_GetInstanceExtensions(&n);
        if (!sdlExts) {
            VKR_LOG("SDL_Vulkan_GetInstanceExtensions: %s", SDL_GetError());
            return false;
        }
        for (Uint32 i = 0; i < n && extCount < 12; i++) {
            exts[extCount++] = sdlExts[i];
        }
#else
        VKR_LOG("built without SDL3: no window support");
        return false;
#endif
    }
    g_vkr.debugUtils = false;
    g_vkr.surfaceCaps2 = false;
#ifdef _WIN32
    /* the swapchain says whether the driver may take exclusive fullscreen
     * (VK_EXT_full_screen_exclusive, rhi_set_exclusive_fullscreen); its
     * surface queries need VK_KHR_get_surface_capabilities2, which SDL may
     * already list */
    if (desc->sdlWindow && vkr_has_instance_ext(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME)) {
        bool listed = false;
        for (uint32_t i = 0; i < extCount; i++) {
            listed =
                listed || strcmp(exts[i], VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME) == 0;
        }
        if (!listed) {
            exts[extCount++] = VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME;
        }
        g_vkr.surfaceCaps2 = true;
    }
#endif
#ifdef ICO_RHI_MOLTENVK
    /* MoltenVK is a portability driver: listed only when asked for. The
     * other builds keep the loader's conformant devices. */
    if (vkr_has_instance_ext(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
        exts[extCount++] = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
        flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
#endif
    bool debug = desc->debugLayers;
#ifdef ICO_RHI_DEBUG_DEFAULT
    debug = true;
#endif
    const char *env = getenv("ICO_VK_VALIDATION");
    if (env && *env) {
        debug = env[0] != '0';
    }
    if (debug) {
        if (vkr_has_layer("VK_LAYER_KHRONOS_validation")) {
            layers[layerCount++] = "VK_LAYER_KHRONOS_validation";
            g_vkr.validationOn = true;
        } else {
            VKR_LOG("debugLayers: VK_LAYER_KHRONOS_validation not installed; continuing without");
        }
        if (vkr_has_instance_ext(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
            exts[extCount++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
            g_vkr.debugUtils = true;
        }
    }
    /* gpu_checkpoints: the debug utils messenger carries the address
     * binding report (vkr_create_device), without the validation layer */
    s_debugUtilsExt = g_vkr.debugUtils;
    if (!s_debugUtilsExt && vkr_env_on("ICO_GPU_CHECKPOINTS") &&
        vkr_has_instance_ext(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
        exts[extCount++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        s_debugUtilsExt = true;
    }

    /* ICO_VK_FAKE_API: a Vulkan 1.1 driver on any device, for the tests
     * (rhi_vk_vk11, rd_pixel_vk11, ...).  Both profiles hold the instance
     * and the device to Vulkan 1.1 (the KHR names of what is core in 1.2
     * and 1.3); =1.1 also hides what a stock 1.1 driver (Adreno 618
     * class) lacks, vkr_device_has_ext: timeline semaphores (the fence
     * ring, vk_sync.c), local read, the driver properties, the image format
     * list, the store op none and dynamic rendering (the VkRenderPass
     * path, vk_renderpass.c); =1.1ext hides nothing (a 1.1 driver with the
     * extensions: dynamic rendering by its KHR name).  =1.0 (issue 158,
     * Android 8; rhi_vk_vk10, rd_pixel_vk10, ...) creates the instance at
     * Vulkan 1.0 as a 1.0 loader would, with
     * VK_KHR_get_physical_device_properties2 (the KHR queries), hides what
     * =1.1 hides, keeps VK_KHR_maintenance1 and VK_KHR_maintenance2 (the
     * device takes them below 1.1, vkr_create_device), and clears the core
     * 1.1 entry points the loader still hands out (vkr_fake_10_entry_points),
     * so a core 1.1 call left unguarded stops the test; =1.0bare is =1.0
     * on a loader without VK_KHR_get_physical_device_properties2 (review
     * finding 5: no extended queries, the optional features off) */
    g_vkr.fakeApi = NULL;
    g_vkr.fakeHideExts = false;
    g_vkr.fakeNoTimeline = false;
    g_vkr.fakeNoProps2 = false;
    {
        const char *fake = getenv("ICO_VK_FAKE_API");
        if (fake && fake[0]) {
            if (strcmp(fake, "1.0") == 0 || strcmp(fake, "1.0bare") == 0) {
                g_vkr.fakeApi = "1.0";
                g_vkr.fakeHideExts = true;
                g_vkr.fakeNoTimeline = true;
                g_vkr.fakeNoProps2 = strcmp(fake, "1.0bare") == 0;
                VKR_LOG("ICO_VK_FAKE_API=%s: the device is used as a Vulkan 1.0 driver (a 1.0 "
                        "instance %s VK_KHR_get_physical_device_properties2) without timeline "
                        "semaphores, %slocal read, driver properties, image format list or store "
                        "op none",
                        fake, g_vkr.fakeNoProps2 ? "without" : "with",
                        VKR_LEGACY_PASSES ? "dynamic rendering, " : "");
            } else if (strcmp(fake, "1.1") == 0) {
                g_vkr.fakeApi = "1.1";
                g_vkr.fakeHideExts = true;
                g_vkr.fakeNoTimeline = true;
                VKR_LOG("ICO_VK_FAKE_API=1.1: the device is used as a Vulkan 1.1 driver without "
                        "timeline semaphores, %slocal read, driver properties, image format list "
                        "or store op none",
                        VKR_LEGACY_PASSES ? "dynamic rendering, " : "");
            } else if (strcmp(fake, "1.1ext") == 0) {
                g_vkr.fakeApi = "1.1ext";
                VKR_LOG("ICO_VK_FAKE_API=1.1ext: the device is used as a Vulkan 1.1 driver with "
                        "the extensions it offers");
            } else {
                VKR_LOG("ICO_VK_FAKE_API=%s: not a known profile (1.0, 1.0bare, 1.1, 1.1ext); "
                        "nothing is hidden",
                        fake);
            }
        }
    }
#ifdef ICO_RHI_MOLTENVK
    uint32_t loaderVersion = VK_API_VERSION_1_0;
    if (!VKR_CHECK(vkEnumerateInstanceVersion(&loaderVersion))) {
        return false;
    }
#else
    uint32_t loaderVersion = volkGetInstanceVersion();
#endif
    /* a Vulkan 1.0 loader (issue 158: Android 8.0 and 8.1, whose loader
     * has no vkEnumerateInstanceVersion, so volk reports 1.0) is taken
     * with VK_KHR_get_physical_device_properties2 when it offers it, for
     * the extended queries the 1.1 core gives (vkr_features2, vkr_props2),
     * and without it otherwise (a driver older than the extension: the
     * device goes on without the extended queries, the optional features
     * off, vkr_has_props2; review finding 5); ICO_VK_FAKE_API=1.0 creates
     * the instance the same way, =1.0bare without the extension */
    const bool fake10 = g_vkr.fakeApi != NULL && strcmp(g_vkr.fakeApi, "1.0") == 0;
    const bool loader10 = loaderVersion < VK_API_VERSION_1_1 || fake10;
    bool props2Ext = false;
    if (loader10 && loaderVersion >= VK_API_VERSION_1_0 && !g_vkr.fakeNoProps2 &&
        vkr_has_instance_ext(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME)) {
        bool listed = false;
        for (uint32_t i = 0; i < extCount; i++) {
            listed = listed ||
                     strcmp(exts[i], VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME) == 0;
        }
        if (!listed) {
            exts[extCount++] = VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME;
        }
        props2Ext = true;
        VKR_LOG("Vulkan %s loader: VK_KHR_get_physical_device_properties2",
                fake10 ? "1.0 (ICO_VK_FAKE_API=1.0)" : "1.0");
    } else if (loader10) {
        VKR_LOG("Vulkan %s loader without VK_KHR_get_physical_device_properties2: the device is "
                "used without the extended queries (the optional features off)",
                g_vkr.fakeNoProps2 ? "1.0 (ICO_VK_FAKE_API=1.0bare)" : "1.0");
    }
    s_instanceApi = loaderVersion < VK_API_VERSION_1_3 ? loaderVersion : VK_API_VERSION_1_3;
    if (g_vkr.fakeApi && s_instanceApi > VK_API_VERSION_1_1) {
        s_instanceApi = VK_API_VERSION_1_1;
    }
    if (fake10) {
        s_instanceApi = VK_API_VERSION_1_0;
    }
    const uint32_t instanceApi = s_instanceApi;
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = desc->appName ? desc->appName : "ico",
        .applicationVersion = 1,
        .pEngineName = "ico rhi",
        .engineVersion = 1,
        .apiVersion = instanceApi,
    };
    VkInstanceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .flags = flags,
        .pApplicationInfo = &app,
        .enabledLayerCount = layerCount,
        .ppEnabledLayerNames = layers,
        .enabledExtensionCount = extCount,
        .ppEnabledExtensionNames = exts,
    };
    if (!VKR_CHECK(vkCreateInstance(&ci, NULL, &g_vkr.instance))) {
        return false;
    }
#ifndef ICO_RHI_MOLTENVK
    volkLoadInstanceOnly(g_vkr.instance);
#endif
    s_features2Khr = NULL;
    s_props2Khr = NULL;
    if (props2Ext) {
        s_features2Khr = (PFN_vkGetPhysicalDeviceFeatures2KHR)vkGetInstanceProcAddr(
            g_vkr.instance, "vkGetPhysicalDeviceFeatures2KHR");
        s_props2Khr = (PFN_vkGetPhysicalDeviceProperties2KHR)vkGetInstanceProcAddr(
            g_vkr.instance, "vkGetPhysicalDeviceProperties2KHR");
        if (s_features2Khr == NULL || s_props2Khr == NULL) {
            VKR_LOG("VK_KHR_get_physical_device_properties2: its queries were not found");
            s_features2Khr = NULL;
            s_props2Khr = NULL;
        }
    }
#ifndef ICO_RHI_MOLTENVK
    if (fake10) {
        vkr_fake_10_entry_points(false);
    }
#endif

    if (g_vkr.debugUtils) {
        VkDebugUtilsMessengerCreateInfoEXT mci = {
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
            .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
            .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
            .pfnUserCallback = vkr_debug_callback,
        };
        VKR_CHECK(vkCreateDebugUtilsMessengerEXT(g_vkr.instance, &mci, NULL, &g_vkr.messenger));
    }
    return true;
}

/* ------------------------------------------------------- device selection */
/* ICO_VK_FAKE_API=1.1 and =1.0: the device extensions a stock Vulkan 1.1
 * driver (Adreno 618 class) does not offer, reported absent (=1.0 keeps
 * VK_KHR_maintenance1 and VK_KHR_maintenance2, which a 1.0 device takes) */
static bool vkr_fake_hidden(const char *name)
{
    static const char *const hidden[] = {
        VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME,
        VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME,
        VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME,
        VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME,
        VK_KHR_LOAD_STORE_OP_NONE_EXTENSION_NAME,
        VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME,
        VK_QCOM_RENDER_PASS_STORE_OPS_EXTENSION_NAME,
#if VKR_LEGACY_PASSES
        VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
#endif
    };
    if (!g_vkr.fakeHideExts) {
        return false;
    }
    for (size_t i = 0; i < sizeof hidden / sizeof hidden[0]; i++) {
        if (strcmp(name, hidden[i]) == 0) {
            return true;
        }
    }
    return false;
}

static bool vkr_device_has_ext(VkPhysicalDevice pd, const char *name)
{
    if (vkr_fake_hidden(name)) {
        return false;
    }
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, NULL);
    VkExtensionProperties *props = calloc(n ? n : 1, sizeof(*props));
    bool found = false;
    if (props && vkEnumerateDeviceExtensionProperties(pd, NULL, &n, props) == VK_SUCCESS) {
        for (uint32_t i = 0; i < n && !found; i++) {
            found = strcmp(props[i].extensionName, name) == 0;
        }
    }
    free(props);
    return found;
}

static bool vkr_format_ok(VkPhysicalDevice pd, VkFormat f, VkFormatFeatureFlags need)
{
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(pd, f, &fp);
    return (fp.optimalTilingFeatures & need) == need;
}

/* External compute (rhi_native.h RhiComputeCaps), answered once at device
 * creation: the device's API version (as the RHI uses it, so
 * ICO_VK_FAKE_API lowers it) is 1.1 or later, the compute stage takes
 * subgroup basic and arithmetic operations, the graphics queue's family
 * also takes compute work, RGBA16F and RGBA16 UNORM are storage images,
 * and the two without-format features are enabled.  shaderFloat16 is
 * reported as offered (VkPhysicalDeviceVulkan12Features, 1.2 and later); the
 * device is made with it (and with shaderInt16, which the upscaler's 16-bit
 * shaders declare) only with the FidelityFX extensions (vkr_create_device,
 * ICO_FFX builds). */
static void vkr_probe_compute(const VkPhysicalDeviceFeatures avail)
{
    RhiComputeCaps *c = &g_vkr.compute;
    memset(c, 0, sizeof(*c));
    g_vkr.queueCompute = false;
    g_vkr.computeFloat16 = false;
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(g_vkr.phys, &qn, NULL);
    VkQueueFamilyProperties *qp = calloc(qn ? qn : 1, sizeof(*qp));
    if (qp) {
        vkGetPhysicalDeviceQueueFamilyProperties(g_vkr.phys, &qn, qp);
        g_vkr.queueCompute =
            g_vkr.queueFamily < qn && (qp[g_vkr.queueFamily].queueFlags & VK_QUEUE_COMPUTE_BIT);
        free(qp);
    }
    c->apiVersionOk = g_vkr.apiVersion >= VK_API_VERSION_1_1;
    VkPhysicalDeviceSubgroupProperties sg = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    if (c->apiVersionOk && vkr_has_props2(g_vkr.phys)) {
        VkPhysicalDeviceProperties2 p2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                          .pNext = &sg};
        vkr_props2(g_vkr.phys, &p2);
        const VkSubgroupFeatureFlags need =
            VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_ARITHMETIC_BIT;
        c->subgroupOk = (sg.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) &&
                        (sg.supportedOperations & need) == need;
    }
    c->storageFormatsOk = vkr_format_ok(g_vkr.phys, VK_FORMAT_R16G16B16A16_SFLOAT,
                                        VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) &&
                          vkr_format_ok(g_vkr.phys, VK_FORMAT_R16G16B16A16_UNORM,
                                        VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) &&
                          avail.shaderStorageImageReadWithoutFormat == VK_TRUE &&
                          avail.shaderStorageImageWriteWithoutFormat == VK_TRUE;
    if (g_vkr.apiVersion >= VK_API_VERSION_1_2 && vkr_has_props2(g_vkr.phys)) {
        VkPhysicalDeviceVulkan12Features f12 = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                       .pNext = &f12};
        vkr_features2(g_vkr.phys, &q);
        g_vkr.computeFloat16 = f12.shaderFloat16 == VK_TRUE;
    }
    c->float16 = g_vkr.computeFloat16;
    c->externalExts = g_vkr.externalExts;
    c->ok = c->apiVersionOk && c->subgroupOk && c->storageFormatsOk && g_vkr.queueCompute;
    c->why = c->ok                 ? NULL
             : !c->apiVersionOk    ? "Vulkan 1.1 is required"
             : !g_vkr.queueCompute ? "the graphics queue takes no compute work"
             : !c->subgroupOk      ? "no compute subgroup basic and arithmetic operations"
                                   : "no RGBA16 storage images or storage image access "
                                     "without a format";
    VKR_LOG("external compute: %s%s%s (api 1.1 %s, subgroup %s, storage formats %s, queue compute "
            "%s, float16 offered %s, the FidelityFX extensions enabled %s)",
            c->ok ? "offered" : "not offered", c->ok ? "" : ": ", c->ok ? "" : c->why,
            c->apiVersionOk ? "yes" : "no", c->subgroupOk ? "yes" : "no",
            c->storageFormatsOk ? "yes" : "no", g_vkr.queueCompute ? "yes" : "no",
            c->float16 ? "yes" : "no", c->externalExts ? "yes" : "no");
}

/* Compute pipelines that store (rhi.h RhiLimits.computeStores: the VU
 * record written by compute dispatches where the vertex shaders cannot
 * store, port/render/rd_vu_record.c), after vkr_probe_compute: wherever
 * the graphics queue's family takes compute work.  A compute shader's
 * storage buffer writes need no feature bit (unlike the vertex stage's
 * vertexPipelineStoresAndAtomics), and nothing here depends on the
 * external compute's set (RhiComputeCaps.ok: subgroups, storage image
 * formats).  ICO_VK_FAKE_NO_COMPUTE_STORES=1 leaves it off, as on a device
 * without it (tests: rhi_vk_nocompute, rd_vuprepass_selftest_nocompute_
 * fallback); the device table's noComputeRecord column (vkr_vu_plain_only)
 * turns it off for a listed device later, in vkr_fill_limits.  The line
 * says which, so a reporter's log names the record's write by itself. */
static void vkr_compute_stores(void)
{
    const char *fake = getenv("ICO_VK_FAKE_NO_COMPUTE_STORES");
    const bool fakeOff = fake && fake[0] && fake[0] != '0';
    g_vkr.computeStores = g_vkr.queueCompute && !fakeOff;
    snprintf(g_vkr.computeStoresOff, sizeof g_vkr.computeStoresOff, "%s",
             g_vkr.computeStores ? ""
             : fakeOff           ? "ICO_VK_FAKE_NO_COMPUTE_STORES"
                                 : "the graphics queue takes no compute work");
    VKR_LOG("compute record stores: %s%s%s (queue compute %s, vertex stores %s)",
            g_vkr.computeStores ? "offered" : "not offered", g_vkr.computeStores ? "" : ": ",
            g_vkr.computeStoresOff, g_vkr.queueCompute ? "yes" : "no",
            g_vkr.vertexStores ? "yes" : "no");
}

/* The one read of ICO_VK_FAKE_LIMITS.  =min is noted for vkr_fill_limits
 * (the RhiLimits at the spec's required values).  =mali clamps the
 * device's limits to a Mali-G68's (Samsung A36 class: four descriptor
 * sets, 128 bytes of push constants, 256-byte storage offsets, 16 sampled
 * images, samplers and storage buffers a stage, 4096 memory allocations,
 * 4000 samplers), so the lavapipe tests run under a phone's limits: the
 * checks in rhi_create_pipeline and vkr_allocate (vk_pipeline.c,
 * vk_resource.c) read props.limits.  A maximum only goes down and an
 * alignment only up. */
static void vkr_fake_limits(void)
{
    const char *e = getenv("ICO_VK_FAKE_LIMITS");
    if (!e || !e[0] || strcmp(e, "0") == 0) {
        return;
    }
    if (strcmp(e, "min") == 0) {
        g_vkr.fakeMinLimits = true; /* applied in vkr_fill_limits */
        return;
    }
    if (strcmp(e, "moltenvk") == 0) {
        /* no limits clamped: the device reports MoltenVK (RhiLimits.moltenvk)
         * and no rasterization-order attachment read; the interlock stays
         * what the device has (the blend ctests) */
        g_vkr.fakeMoltenvk = true;
        VKR_LOG("ICO_VK_FAKE_LIMITS=moltenvk: the device is reported as MoltenVK, without the "
                "attachment read");
        return;
    }
    if (strcmp(e, "mali") != 0) {
        VKR_LOG("ICO_VK_FAKE_LIMITS=%s: not a known profile (mali, min, moltenvk); the limits are "
                "the device's",
                e);
        return;
    }
    VkPhysicalDeviceLimits *l = &g_vkr.props.limits;
#define VKR_FAKE_MAX(f, v)                                                                         \
    do {                                                                                           \
        if (l->f > (v)) {                                                                          \
            l->f = (v);                                                                            \
        }                                                                                          \
    } while (0)
#define VKR_FAKE_MIN(f, v)                                                                         \
    do {                                                                                           \
        if (l->f < (v)) {                                                                          \
            l->f = (v);                                                                            \
        }                                                                                          \
    } while (0)
    VKR_FAKE_MAX(maxBoundDescriptorSets, 4u);
    VKR_FAKE_MAX(maxPushConstantsSize, 128u);
    VKR_FAKE_MIN(minStorageBufferOffsetAlignment, 256u);
    VKR_FAKE_MIN(minUniformBufferOffsetAlignment, 16u);
    VKR_FAKE_MAX(maxPerStageDescriptorSampledImages, 16u);
    VKR_FAKE_MAX(maxPerStageDescriptorSamplers, 16u);
    VKR_FAKE_MAX(maxPerStageDescriptorStorageBuffers, 16u);
    VKR_FAKE_MAX(maxFragmentOutputAttachments, 8u);
    VKR_FAKE_MAX(maxVertexInputBindingStride, 2048u);
    VKR_FAKE_MIN(nonCoherentAtomSize, 64u);
    VKR_FAKE_MAX(maxMemoryAllocationCount, 4096u);
    VKR_FAKE_MAX(maxSamplerAllocationCount, 4000u);
    /* the VS->PS interface and the index values (issue 95): a Mali-G52's
     * 128 components, and the least maxDrawIndexedIndexValue (no
     * fullDrawIndexUint32, which the profile also reports absent) */
    VKR_FAKE_MAX(maxVertexOutputComponents, 128u);
    VKR_FAKE_MAX(maxFragmentInputComponents, 128u);
    VKR_FAKE_MAX(maxDrawIndexedIndexValue, (1u << 24) - 1u);
#undef VKR_FAKE_MAX
#undef VKR_FAKE_MIN
    g_vkr.fakeLimits = "mali";
    VKR_LOG("ICO_VK_FAKE_LIMITS=mali: the device's limits are clamped to a Mali-G68's");
}

/* The format behind RHI_FMT_D32F_S8.  The spec guarantees one of
 * D32_SFLOAT_S8_UINT and D24_UNORM_S8_UINT as an attachment; D32 is
 * preferred.  Either is taken only with the sampled and transfer uses too:
 * the fog and the effects depth sample the scene's depth or a copy of it
 * (rd_core.c rd__sampled_depth; on D24S8 the copy first), and the tests' depth
 * readbacks copy it out (rd_replay.c rd__read_target_depth).  When
 * neither has them all, D32 unless only D24 is an attachment.
 * ICO_VK_FAKE_D24S8=1 takes D24 where the device has it (tests:
 * rhi_vk_d24s8). */
static VkFormat vkr_choose_depth_stencil(VkPhysicalDevice pd, bool *fake)
{
    const VkFormatFeatureFlags ds = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    const VkFormatFeatureFlags all = ds | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                     VK_FORMAT_FEATURE_TRANSFER_SRC_BIT |
                                     VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    const char *e = getenv("ICO_VK_FAKE_D24S8");
    *fake = e && e[0] && e[0] != '0';
    const bool d24 = vkr_format_ok(pd, VK_FORMAT_D24_UNORM_S8_UINT, all);
    const bool d32 = vkr_format_ok(pd, VK_FORMAT_D32_SFLOAT_S8_UINT, all);
    if (d24 && (*fake || !d32)) {
        return VK_FORMAT_D24_UNORM_S8_UINT;
    }
    if (!d32 && !d24 && !vkr_format_ok(pd, VK_FORMAT_D32_SFLOAT_S8_UINT, ds) &&
        vkr_format_ok(pd, VK_FORMAT_D24_UNORM_S8_UINT, ds)) {
        return VK_FORMAT_D24_UNORM_S8_UINT;
    }
    return VK_FORMAT_D32_SFLOAT_S8_UINT;
}

/* "; device 10de:1b80; driver NVIDIA 581.57, version 581.57" for the
 * adapter line: the PCI vendor and device ids (the form d3d12_device.c's
 * unnamed adapter takes), the driver's name and its own version text
 * (VK_KHR_driver_properties, core in Vulkan 1.2; a Vulkan 1.1 device
 * without the extension has neither: "driver (unnamed)", driverID 0, which
 * rhi_driver_version.h reads as unknown, the vendor id deciding), and
 * driverVersion decoded the vendor's way (rhi_driver_version.h) */
static char s_driverText[768];

/* the robust access in force, for RhiLimits.robustText, and whether it is
   off by the default (RhiLimits.robustDefaultOff) */
static char s_robustText[160];

static bool s_robustDefaultOff;

static void vkr_driver_text(VkPhysicalDevice pd, const VkPhysicalDeviceProperties *p)
{
    VkPhysicalDeviceDriverProperties dp = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES,
    };
    /* the extended query exists (vkr_has_props2): a Vulkan 1.0 device
     * without it reads as a 1.1 device without the extension */
    g_vkr.driverProps =
        vkr_has_props2(pd) && (vkr_effective_api(p->apiVersion) >= VK_API_VERSION_1_2 ||
                               vkr_device_has_ext(pd, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME));
    VkPhysicalDeviceProperties2 p2 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
        .pNext = g_vkr.driverProps ? &dp : NULL,
    };
    char ver[32];
    vkr_props2(pd, &p2);
    dp.driverName[VK_MAX_DRIVER_NAME_SIZE - 1] = '\0';
    dp.driverInfo[VK_MAX_DRIVER_INFO_SIZE - 1] = '\0';
    rhi_driver_version_text(p->vendorID, (uint32_t)dp.driverID, p->driverVersion, ver, sizeof ver);
    g_vkr.driverID = (uint32_t)dp.driverID;
    snprintf(g_vkr.driverVersion, sizeof g_vkr.driverVersion, "%s", ver);
    /* the compiler's own line (Qualcomm: "Compiler Version: E031.41.03.47"),
     * the driver's text up to the line's end */
    g_vkr.compilerVersion[0] = '\0';
    {
        const char *c = strstr(dp.driverInfo, "Compiler Version:");
        if (c != NULL) {
            const size_t n = strcspn(c, "\r\n");
            snprintf(g_vkr.compilerVersion, sizeof g_vkr.compilerVersion, "%.*s", (int)n, c);
        }
    }
    /* one line in the log (issue 123: Qualcomm's text has newlines); the
     * compiler line above was cut at the line's end first */
    rhi_text_one_line(dp.driverName);
    rhi_text_one_line(dp.driverInfo);
    snprintf(g_vkr.driverName, sizeof g_vkr.driverName, "%s", dp.driverName);
    /* a Mesa driver writes its Mesa version into driverInfo ("Mesa 25.3.0-devel
     * (git-bbdd688)"); a build from Mesa's main branch carries "-devel" */
    rhi_mesa_version_parse(dp.driverName, dp.driverInfo, &g_vkr.mesa);
    char mesaText[40] = "";
    if (g_vkr.mesa.known) {
        /* the summary line and the device line name the Mesa version apart
         * from the driver's own text: a build's driverInfo may carry only a
         * commit, and the version is what a report is compared by */
        char m[32];
        snprintf(mesaText, sizeof mesaText, ", %s",
                 rhi_mesa_version_text(&g_vkr.mesa, m, sizeof m));
    }
    snprintf(s_driverText, sizeof s_driverText, "; device %04x:%04x; driver %s%s%s, version %s%s",
             (unsigned)p->vendorID, (unsigned)p->deviceID,
             dp.driverName[0] ? dp.driverName : "(unnamed)", dp.driverInfo[0] ? " " : "",
             dp.driverInfo, ver, mesaText);
}

/* Whether the device has timeline semaphores at the version it is used at
 * (api, vkr_effective_api): VkPhysicalDeviceVulkan12Features at 1.2 and
 * later, VK_KHR_timeline_semaphore's own features below */
static bool vkr_device_timeline(VkPhysicalDevice pd, uint32_t api)
{
    if (api >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceVulkan12Features f12 = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 f2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                        .pNext = &f12};
        vkr_features2(pd, &f2);
        return f12.timelineSemaphore == VK_TRUE;
    }
    if (!vkr_device_has_ext(pd, VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME)) {
        return false;
    }
    VkPhysicalDeviceTimelineSemaphoreFeaturesKHR ft = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 f2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                    .pNext = &ft};
    vkr_features2(pd, &f2);
    return ft.timelineSemaphore == VK_TRUE;
}

/* Returns a score (higher is better) or -1 when the device cannot run the
 * renderer.  *outQueue receives the graphics(+present) queue family.  The
 * device needs Vulkan 1.1 (at the version it is used at,
 * vkr_effective_api), or Vulkan 1.0 with VK_KHR_maintenance1 (issue 158,
 * Android 8: the negative-height viewport, vk_cmd.c rhi_cmd_set_viewport,
 * and the transfer format features; VK_KHR_maintenance2, the UINT view's
 * usage, vk_resource.c, is taken when offered); dynamic rendering (core
 * 1.3 or VK_KHR_dynamic_rendering, never below 1.1: it needs 1.1's
 * multiview and render pass 2) and timeline semaphores score instead of
 * being required (without them the VkRenderPass path, vk_renderpass.c, and
 * the fence ring, vk_sync.c; with VKR_LEGACY_PASSES at 0 dynamic rendering
 * is required again) */
static int vkr_rate_device(VkPhysicalDevice pd, uint32_t *outQueue, const char **why)
{
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(pd, &p);
    const uint32_t api = vkr_effective_api(p.apiVersion);
    const bool core11 = api >= VK_API_VERSION_1_1;
    if (!core11 && !vkr_device_has_ext(pd, VK_KHR_MAINTENANCE_1_EXTENSION_NAME)) {
        *why = "Vulkan 1.0 without VK_KHR_maintenance1 (1.1, or 1.0 with it, is required)";
        return -1;
    }
    bool core13 = vkr_core13(p.apiVersion);
    const bool dynamic =
        core13 || (core11 && vkr_device_has_ext(pd, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME));
#if !VKR_LEGACY_PASSES
    if (!dynamic) {
        *why = "no dynamic rendering";
        return -1;
    }
#endif
    if (g_vkr.surface && !vkr_device_has_ext(pd, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
        *why = "no swapchain extension";
        return -1;
    }
    /* dualSrcBlend is optional (rd's two-pass blend fallback covers its
     * absence, RhiLimits.dualSourceBlend); a device with it is preferred
     * over an otherwise equal one */
    VkPhysicalDeviceFeatures f;
    vkGetPhysicalDeviceFeatures(pd, &f);
    const bool timeline = vkr_device_timeline(pd, api);
    const VkFormatFeatureFlags rt =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    const VkFormatFeatureFlags ds = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (!vkr_format_ok(pd, VK_FORMAT_R8G8B8A8_UNORM,
                       rt | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT) ||
        !vkr_format_ok(pd, VK_FORMAT_R8G8B8A8_UINT, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) ||
        !vkr_format_ok(pd, VK_FORMAT_R8_UNORM, rt) ||
        (!vkr_format_ok(pd, VK_FORMAT_D32_SFLOAT_S8_UINT, ds) &&
         !vkr_format_ok(pd, VK_FORMAT_D24_UNORM_S8_UINT, ds))) {
        *why = "a required format (RGBA8, RGBA8_UINT, R8, and D32F_S8 or D24S8) is missing";
        return -1;
    }

    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, NULL);
    VkQueueFamilyProperties *qp = calloc(qn ? qn : 1, sizeof(*qp));
    if (!qp) {
        return -1;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, qp);
    int64_t found = -1;
    for (uint32_t i = 0; i < qn && found < 0; i++) {
        if (!(qp[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            continue;
        }
        if (g_vkr.surface) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, g_vkr.surface, &present);
            if (!present) {
                continue;
            }
        }
        found = i;
    }
    free(qp);
    if (found < 0) {
        *why = "no graphics queue that can present";
        return -1;
    }
    *outQueue = (uint32_t)found;

    int score = 0;
    switch (p.deviceType) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        score = 1000;
        break;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        score = 500;
        break;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
        score = 200;
        break;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
        score = 100;
        break;
    default:
        score = 50;
        break;
    }
    if (core13) {
        score += 10;
    }
    /* a Vulkan 1.1 device is preferred over a 1.0 one */
    if (core11) {
        score += 10;
    }
    if (f.dualSrcBlend) {
        score += 5;
    }
    /* a device with them is preferred over an otherwise equal one */
    if (dynamic) {
        score += 20;
    }
    if (timeline) {
        score += 20;
    }
    return score;
}

/* the devices the last pick looked at (rhi_adapter_list) and [video]
   adapter (rhi_set_adapter_wanted, from the dispatcher before each
   rhi_init) */
static RhiAdapterInfo s_adapters[RHI_MAX_ADAPTERS];

static uint32_t s_adapterCount;

static char s_adapterWanted[256];

/* The device: ICO_VK_DEVICE=<index> or a substring of the device name
 * when set (it wins), else [video] adapter's exact name among the devices
 * that can run the renderer, else the highest score (the first of equals).
 * One line lists every device and says which was picked and why. */
static bool vkr_pick_device(void)
{
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(g_vkr.instance, &n, NULL);
    s_adapterCount = 0;
    if (n == 0) {
        VKR_LOG("no Vulkan devices");
        rhi_start_note("vulkan", "no graphics device offers Vulkan");
        return false;
    }
    VkPhysicalDevice *pds = calloc(n, sizeof(*pds));
    uint32_t *queues = calloc(n, sizeof(*queues));
    if (!pds || !queues) {
        free(pds);
        free(queues);
        return false;
    }
    vkEnumeratePhysicalDevices(g_vkr.instance, &n, pds);
    const char *force = getenv("ICO_VK_DEVICE");
    const bool forcing = force && *force;
    const char *names[RHI_MAX_ADAPTERS];
    int autoPick = -1, forcePick = -1, autoBest = -1, forceBest = -1;
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(pds[i], &p);
        const char *why = "";
        const int score = vkr_rate_device(pds[i], &queues[i], &why);
        if (i < RHI_MAX_ADAPTERS) {
            RhiAdapterInfo *a = &s_adapters[i];
            memset(a, 0, sizeof(*a));
            snprintf(a->name, sizeof(a->name), "%s", p.deviceName);
            a->score = score;
            a->suitable = score >= 0 && p.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU;
            a->why = score < 0 ? why : a->suitable ? NULL : "a software renderer";
            a->software = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
            names[i] = score >= 0 ? a->name : NULL;
            s_adapterCount = i + 1;
        }
        if (score < 0) {
            VKR_LOG("device %u (%s) unsuitable: %s", i, p.deviceName, why);
            continue;
        }
        if (score > autoBest) {
            autoBest = score;
            autoPick = (int)i;
        }
        if (forcing) {
            char idx[16];
            snprintf(idx, sizeof(idx), "%u", i);
            if ((strcmp(force, idx) == 0 || strstr(p.deviceName, force)) && score > forceBest) {
                forceBest = score;
                forcePick = (int)i;
            }
        }
    }
    int pick = autoPick;
    bool byAuto = true; /* the automatic rule's pick, not a device named */
    char source[320];
    snprintf(source, sizeof(source), "automatic");
    if (forcing) {
        if (forcePick >= 0) {
            pick = forcePick;
            byAuto = false;
            snprintf(source, sizeof(source), "ICO_VK_DEVICE=%s", force);
        } else {
            snprintf(source, sizeof(source), "automatic; ICO_VK_DEVICE=%s matched no device",
                     force);
        }
    } else if (s_adapterWanted[0] != '\0' && autoPick >= 0) {
        const int want = rhi_adapter_match(s_adapterWanted, names, (int)s_adapterCount);
        if (want >= 0) {
            pick = want;
            byAuto = false;
            snprintf(source, sizeof(source), "[video] adapter \"%s\"", s_adapterWanted);
        } else {
            VKR_LOG("[video] adapter \"%s\" is not among the devices; automatic pick",
                    s_adapterWanted);
        }
    }
    if (autoPick >= 0 && autoPick < RHI_MAX_ADAPTERS) {
        s_adapters[autoPick].automatic = true;
    }
    if (pick >= 0 && pick < RHI_MAX_ADAPTERS) {
        s_adapters[pick].current = true;
    }
    {
        char text[RHI_MAX_ADAPTERS * 320];
        rhi_adapter_list_text(s_adapters, (int)s_adapterCount, text, sizeof(text));
        if (pick >= 0) {
            VKR_LOG("devices: %s; picked %d (%s)", text, pick, source);
        } else {
            VKR_LOG("devices: %s; none picked", text);
        }
    }
    /* issue 243: Automatic on a Linux desktop prefers a graphics chip on
       any API; while the window asks it (rhi_start_note.h
       rhi_soft_set_refused), a software device the automatic rule picked
       (only when no graphics chip can run the renderer) does not start, so
       the window tries OpenGL, then OpenGL ES, and comes back here with
       the switch off when every one draws with the processor */
    if (rhi_adapter_refuse_software(s_adapters, (int)s_adapterCount, pick, byAuto,
                                    rhi_soft_refused())) {
        VKR_LOG("passed over device %d (%s): a software renderer, the processor draws every "
                "picture; Automatic tries the next graphics API for a graphics chip first",
                pick, s_adapters[pick].name);
        rhi_soft_note_passed("vulkan", s_adapters[pick].name);
        rhi_start_note("vulkan",
                       "the only Vulkan device is a software renderer (%s), which draws with the "
                       "processor",
                       s_adapters[pick].name);
        free(pds);
        free(queues);
        return false;
    }
    uint32_t bestQueue = 0;
    if (pick >= 0) {
        g_vkr.phys = pds[pick];
        bestQueue = queues[pick];
    }
    free(pds);
    free(queues);
    if (pick < 0) {
        VKR_LOG("no suitable Vulkan device");
        /* the failed-start box's line: what vkr_rate_device requires */
        rhi_start_note("vulkan", "no graphics device has what the game needs (Vulkan 1.1, or "
                                 "Vulkan 1.0 with its maintenance1 extension, and a few "
                                 "picture formats; the log names what each device lacks)");
        return false;
    }
    g_vkr.queueFamily = bestQueue;
    vkGetPhysicalDeviceProperties(g_vkr.phys, &g_vkr.props);
    /* the on-screen notice and the Graphics API row's words (issue 243) */
    rhi_soft_note_device(g_vkr.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU,
                         g_vkr.props.deviceName);
    vkr_driver_text(g_vkr.phys, &g_vkr.props);
    vkr_fake_limits();
#ifdef ICO_RHI_MOLTENVK
    g_vkr.moltenvk =
        g_vkr.fakeMoltenvk || rhi_driver_is_moltenvk(g_vkr.props.vendorID, g_vkr.driverID, 1);
#else
    g_vkr.moltenvk =
        g_vkr.fakeMoltenvk || rhi_driver_is_moltenvk(g_vkr.props.vendorID, g_vkr.driverID, 0);
#endif
    /* the device table (vk_device_table.c, docs/port/DEVICE_TABLE.md): the
       rows this device matches, with the tests' fakes, once, before every
       rule that reads them (g_vkr.devTable), and their lines */
    vkr_device_table_start(s_driverText[0] == ';' ? s_driverText + 2 : NULL, vkr_loader_custom());
    vkr_tile_rule_apply(); /* the barrier scopes and the submission wait (rhi_tile_rule.h) */
    vkGetPhysicalDeviceMemoryProperties(g_vkr.phys, &g_vkr.memProps);
    /* the heaps, and the one uploads (the renderer's ring, texture
       pack uploads) come from: a device-local, host-visible type first
       (vkr_allocate), which without resizable BAR is a window of about
       256 MB that every upload buffer shares: under 1 GB it takes uploads
       of up to 16 MB only, and a full window sends them to system memory
       (vk_memory.c) */
    for (uint32_t i = 0; i < g_vkr.memProps.memoryHeapCount; i++) {
        const VkMemoryHeap *mh = &g_vkr.memProps.memoryHeaps[i];
        VKR_LOG("memory heap %u: %llu MB%s", i, (unsigned long long)(mh->size >> 20),
                (mh->flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? ", device-local" : "");
    }
    {
        const VkMemoryPropertyFlags up = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        uint32_t i = 0;
        while (i < g_vkr.memProps.memoryTypeCount &&
               (g_vkr.memProps.memoryTypes[i].propertyFlags & up) != up) {
            i++;
        }
        if (i < g_vkr.memProps.memoryTypeCount) {
            const uint32_t heap = g_vkr.memProps.memoryTypes[i].heapIndex;
            if (vkr_memory_small_window(&g_vkr.memProps, i)) {
                VKR_LOG("uploads prefer memory heap %u (device-local and host-visible; a %llu MB "
                        "window: uploads over %llu MB go through system memory)",
                        heap, (unsigned long long)(g_vkr.memProps.memoryHeaps[heap].size >> 20),
                        (unsigned long long)(VKR_SMALL_WINDOW_MAX_BYTES >> 20));
            } else {
                VKR_LOG("uploads prefer memory heap %u (device-local and host-visible)", heap);
            }
        } else {
            VKR_LOG("uploads use host memory (no device-local, host-visible type)");
        }
    }
    snprintf(g_vkr.adapterName, sizeof(g_vkr.adapterName), "%s", g_vkr.props.deviceName);
    bool fake = false;
    g_vkr.dsFormat = vkr_choose_depth_stencil(g_vkr.phys, &fake);
    g_vkr.dsSampled =
        vkr_format_ok(g_vkr.phys, g_vkr.dsFormat, VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT);
    /* D32_SFLOAT as an attachment alone is optional: the effects depth (the
     * depth-only D32F buffer of rd_present.c) is the one user.  Some Vulkan
     * 1.0 drivers (Adreno 505 on a 1.0.61 driver) have it sampled and
     * copyable only.  ICO_VK_FAKE_NO_D32F_ATTACHMENT=1 hides the bit. */
    {
        const char *noD32 = getenv("ICO_VK_FAKE_NO_D32F_ATTACHMENT");
        const bool fakeNoD32 = noD32 && noD32[0] && noD32[0] != '0';
        g_vkr.d32fAttachment =
            !fakeNoD32 && vkr_format_ok(g_vkr.phys, VK_FORMAT_D32_SFLOAT,
                                        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
        VKR_LOG("depth D32F attachment: %s%s",
                g_vkr.d32fAttachment ? "yes" : "no (the effects depth is off)",
                fakeNoD32 ? " (ICO_VK_FAKE_NO_D32F_ATTACHMENT)" : "");
    }
    if (g_vkr.dsFormat == VK_FORMAT_D24_UNORM_S8_UINT) {
        VKR_LOG("depth-stencil: D24S8 in use%s, 24-bit depth (the scene depth has less precision "
                "than the 32-bit float of D32S8)",
                fake ? " (ICO_VK_FAKE_D24S8)" : "");
    }
    return true;
}

/* The sample counts every multisampled target the renderer makes takes
 * (RhiLimits.msaaCounts): the framebuffer and sampled-image limits, and the
 * image format queries of the colour formats (RGBA8 UNORM and UINT) and the
 * scene's depth-stencil, each as an attachment that is sampled and copied
 * from (resolves read it as a transfer source) */
static uint32_t vkr_msaa_counts(void)
{
    const VkPhysicalDeviceLimits *l = &g_vkr.props.limits;
    uint32_t counts =
        (uint32_t)(l->framebufferColorSampleCounts & l->framebufferDepthSampleCounts &
                   l->framebufferStencilSampleCounts & l->sampledImageColorSampleCounts &
                   l->sampledImageIntegerSampleCounts & l->sampledImageDepthSampleCounts);

    const struct {
        VkFormat f;
        VkImageUsageFlags u;
    } q[3] = {
        {VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                       VK_IMAGE_USAGE_SAMPLED_BIT |
                                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT},
        {VK_FORMAT_R8G8B8A8_UINT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT},
        {g_vkr.dsFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                             VK_IMAGE_USAGE_TRANSFER_SRC_BIT},
    };

    for (int i = 0; i < 3; i++) {
        VkImageFormatProperties ip;
        if (vkGetPhysicalDeviceImageFormatProperties(g_vkr.phys, q[i].f, VK_IMAGE_TYPE_2D,
                                                     VK_IMAGE_TILING_OPTIMAL, q[i].u, 0,
                                                     &ip) != VK_SUCCESS) {
            return 1u;
        }
        counts &= (uint32_t)ip.sampleCounts;
    }
    /* the renderer's counts: 2, 4, 8 */
    counts &= (uint32_t)(VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT |
                         VK_SAMPLE_COUNT_8_BIT);
    VKR_LOG("multisampling: sample counts 0x%x%s", counts | 1u,
            (counts & ~1u) != 0u ? "" : " (single sampling only)");
    return counts | 1u;
}

/* The tile-based phones' rule and the loss ladder (rhi_tile_rule.h, issues
 * 179 and 211): the barrier scopes and the submission wait this device
 * runs (VkrState.tile), decided once the device is picked and before it is
 * made (the calibrated timestamps' extension follows the wait, vk_tsclock.c
 * vkr_tsclock_pick).  A tile-based phone GPU (rhi_tile_phone): every
 * Android GPU, and iOS through MoltenVK; a Mac (MoltenVK on macOS) and a
 * Qualcomm or Turnip desktop keep v0.11.3's narrow scopes and polled wait.
 * The device table's NARROW_SCOPES gives a phone GPU v0.11.3's narrow
 * scopes alone (row powervr-android), until a start after a lost one.
 * No setting: the tests alone pick, ICO_VK_FAKE_VENDOR=<id> (0x13B5 for Arm)
 * a phone GPU of that vendor for this rule alone, nothing else, and
 * ICO_VK_FAKE_SCOPES=wide or narrow the scopes alone on any device.  Two
 * lines, each switch's value and why, and a third on a phone after a lost
 * start (the VU pre-pass off for this start, RhiLimits.vuPrepassLoss): the
 * reporter's next log is read by them (with them present and no loss, the
 * cause was one of the two). */
static void vkr_tile_rule_apply(void)
{
    /* the phone: the device table's TILE_PHONE (rows android, every Android
       GPU, and ios, Apple's phone and tablet GPUs through MoltenVK; the
       tests' ICO_VK_FAKE_VENDOR a tile-based vendor's id), evaluated at the
       pick (vk_device_table.c) */
    const bool faked = g_vkr.devFakes.vendorSet != 0;
    const uint32_t vendor = faked ? g_vkr.devFakes.vendor : g_vkr.props.vendorID;
    const char *name = rhi_tile_vendor_name(vendor);
    const bool phone = g_vkr.devTable->value[RHI_DC_TILE_PHONE] != 0;
    /* the scopes alone: the device table's NARROW_SCOPES (row
       powervr-android, Imagination's GPUs on Android; the faked vendor's as
       that vendor's GPU on Android has it), v0.11.3's narrow scopes on that
       phone GPU until a start after a lost one */
    const bool narrowRow = g_vkr.devTable->value[RHI_DC_NARROW_SCOPES] != 0;
    char device[80];
    snprintf(device, sizeof device, "%s, vendor 0x%04X%s",
             g_vkr.moltenvk ? "MoltenVK"
             : name         ? name
                            : "an Android GPU",
             (unsigned)vendor, faked ? " (ICO_VK_FAKE_VENDOR)" : "");
    const char *row = getenv("ICO_LOSS_ROW");
    rhi_tile_rule(getenv("ICO_VK_FAKE_SCOPES"), phone, narrowRow, device, rhi_tile_loss_row(row),
                  &g_vkr.tile);
    VKR_LOG("barriers: %s: %s", g_vkr.tile.wideWhy,
            g_vkr.tile.wide
                ? "every buffer barrier waits for and is seen by the vertex input, vertex, "
                  "fragment, compute and copy stages, and each command list begins with one "
                  "barrier over attachment and copy writes; the renderer uploads the "
                  "textures and the fog's table before the VU pre-pass"
                : "each buffer barrier names only the stages that can touch the buffer, a "
                  "command list's opening barrier only attachments and its closing one the "
                  "copies; the renderer uploads the textures and the fog's table "
                  "after the VU pre-pass");
    VKR_LOG("submission wait: %s: %s", g_vkr.tile.polledWhy,
            g_vkr.tile.polled
                ? "a frame slot's wait that blocks past 50 ms becomes 4 ms timed waits reading "
                  "its timestamps and the submission counter (the trace of a stalled replay's "
                  "GPU clock line), calibrated timestamps enabled where offered"
                : "one wait without a time limit for a frame slot, nothing of its work read "
                  "while it runs: a stalled replay's GPU clock line has no trace (which "
                  "of its stamps were written while the CPU waited, the longest stretch with "
                  "nothing new, a second run of its first list are not measured) and calibrated "
                  "timestamps are not enabled (a stalled replay's start is placed from its "
                  "wait's end, not on the CPU's clock)");
    if (g_vkr.tile.noPrepass) {
        VKR_LOG("VU pre-pass: off for this start on a tile-based phone GPU (%s; %s; nothing "
                "written to the settings): the renderer's VU pre-pass line says so",
                device, g_vkr.tile.prepassWhy);
    } else if (g_vkr.tile.prepassKept) {
        VKR_LOG("VU pre-pass: kept on a tile-based phone GPU after a lost start (%s; the loss "
                "ladder takes every other attempt off this start and the pre-pass only after "
                "%u starts in a row lost the device; nothing written to the settings)",
                device, (unsigned)RHI_TILE_PREPASS_ROW);
    }
}

/* The driver rows and their override (rhi_pass_row.h) over legacyPasses
 * as the device's version and extensions set it: VkRenderPass objects on a
 * device of a row (Intel's Windows driver at Vulkan 1.3.215 or older,
 * whose vkCmdBeginRendering crashed in the reporter's first picture after
 * a live switch to 2x; Qualcomm's own driver, whose GPU hangs inside a
 * dynamic rendering pass about once in 500 pictures, issue 123), or
 * wherever ICO_VK_LEGACY_PASSES ([dev] legacy_passes) is 1; with it 0,
 * dynamic rendering wherever offered.
 * One line when either changes the path or the override asks for what the
 * device cannot give.  Without the VkRenderPass path in the build
 * (VKR_LEGACY_PASSES 0) neither applies. */
static void vkr_pass_row_apply(void)
{
    g_vkr.legacyWhy = NULL;
    g_vkr.passRowHit = false;
    g_vkr.passRowQcom = false;
#if VKR_LEGACY_PASSES
    const int ov = rhi_vk_pass_override(getenv("ICO_VK_LEGACY_PASSES"));
    /* the device table's PASS_OBJECTS (rows intel-windows-1.3.215 and
       qualcomm-android, rhi_pass_row.h), evaluated at the pick: the store
       passes' throwaway targets follow Intel's row whatever the path
       (RhiLimits.storePassTarget); Qualcomm's row moves only the passes
       (issue 123).  ICO_VK_FAKE_PASS_ROW=qualcomm (the tests alone) puts any
       device off Intel's row on Qualcomm's, nothing else of it faked */
    const bool fakeQcom = g_vkr.devFakes.passRowQualcomm != 0;
#ifdef __ANDROID__
    const int android = 1;
#else
    const int android = 0;
#endif
    const char *intelRow, *qcomRow;
    rhi_device_pass_rows(g_vkr.devTable, &intelRow, &qcomRow);
    if (!intelRow && !qcomRow && !android &&
        rhi_vk_pass_row_qualcomm(g_vkr.props.vendorID, g_vkr.driverID, 1) != NULL) {
        VKR_LOG("render passes: dynamic rendering on Qualcomm's own driver: its row (VkRenderPass "
                "objects, issue 123) is Android's alone, its evidence the Adreno 740 and 710 "
                "there");
    }
    const char *row = intelRow ? intelRow : qcomRow;
    g_vkr.passRowHit = intelRow != NULL;
    if (g_vkr.legacyPasses) {
        if (ov == 0) {
            VKR_LOG("render passes: [dev] legacy_passes = false (ICO_VK_LEGACY_PASSES=0) asks for "
                    "dynamic rendering, which this device does not offer: VkRenderPass objects");
        }
        return;
    }
    if (ov == 1) {
        g_vkr.legacyPasses = true;
        g_vkr.legacyWhy = "[dev] legacy_passes = true";
        VKR_LOG("render passes: VkRenderPass objects, not dynamic rendering: [dev] legacy_passes "
                "= true (ICO_VK_LEGACY_PASSES=1)%s",
                row ? "; the driver row gives them too" : "");
    } else if (row && ov == 0) {
        VKR_LOG("render passes: dynamic rendering on %s, as [dev] legacy_passes = false "
                "(ICO_VK_LEGACY_PASSES=0) asks (the row would give VkRenderPass objects)",
                row);
    } else if (row) {
        g_vkr.legacyPasses = true;
        g_vkr.legacyWhy = row;
        g_vkr.passRowQcom = qcomRow != NULL; /* RhiLimits.passObjectsRow */
        VKR_LOG("render passes: VkRenderPass objects, not dynamic rendering: %s%s; [dev] "
                "legacy_passes = false (ICO_VK_LEGACY_PASSES=0) gives dynamic rendering",
                row, fakeQcom && qcomRow ? " (ICO_VK_FAKE_PASS_ROW=qualcomm)" : "");
    }
#endif
}

/* The subpass read (vk_internal.h vkr_subpass_class, vk_renderpass.c;
 * RhiLimits.localReadSubpass): on the VkRenderPass path, a pass of one
 * RGBA8 colour target and a depth target reads its own colour as an input
 * attachment of its one subpass after a barrier its self-dependency
 * allows, all of it Vulkan 1.0 core, so DATE's stencil setup
 * (port/render/rd_replay_tiler.c) no longer ends the scene's pass for an
 * R8 snapshot on a device without dynamic rendering (issue 179's
 * Mali-G52 on Vulkan 1.1; the Adreno 740 under Qualcomm's row, the Intel
 * driver row).  Its shape is the device's for the run: every RGBA8 render
 * target in GENERAL with the input-attachment usage, which a driver may
 * answer by keeping its framebuffer compression off, and a new kind of GPU
 * work on drivers that lost the device before.  So it is decided here per
 * device and driver (../rhi_subpass_verdict.h): an earlier start's probe's
 * verdict, kept in a file beside the pipeline cache file, or, with none,
 * on for this start's probe (DATE's self-test, then the read timed against
 * the R8 snapshot and a plain pass on a target of the shape timed against
 * one without it: port/render/rd_subpass_probe.c), the mark "probing"
 * written first so a start that ends inside it (a loss, a GPU hang, a
 * crash) leaves the read refused for good.  Off without a probe where it
 * cannot decide: no GPU timestamps (the PowerVR B-Series), no file (the
 * tools and the tests; ICO_VK_SUBPASS_VERDICT=<file> names one for the
 * tests).  [dev] subpass_read = on (ICO_VK_SUBPASS_READ=1) forces it on
 * any VkRenderPass path without the probe (DATE's self-test still
 * decides), = off (=0) forces it off; ICO_VK_FAKE_NO_DST keeps it off.
 * One line either way. */
static void vkr_subpass_read_decide(void)
{
    g_vkr.subpassRead = false;
    g_vkr.subpassRoute = g_vkr.subpassProbe = g_vkr.subpassOffDefault = false;
    g_vkr.subpassPasses = g_vkr.subpassSkipped = g_vkr.subpassMisfit = 0;
    g_vkr.subpassWhy[0] = g_vkr.subpassFile[0] = g_vkr.subpassKey[0] = '\0';
    if (!g_vkr.legacyPasses) {
        return;
    }
    g_vkr.subpassRoute = !g_vkr.localRead;
    const char *env = getenv("ICO_VK_SUBPASS_READ");
    const int ask = env && env[0] ? (env[0] != '0' ? 1 : 0) : -1;
    const char *noDst = getenv("ICO_VK_FAKE_NO_DST");
    const bool fake = noDst && noDst[0] && noDst[0] != '0';
    /* the verdict file: the tests' name, else beside the pipeline cache */
    const char *named = getenv("ICO_VK_SUBPASS_VERDICT");
    if (named && named[0]) {
        snprintf(g_vkr.subpassFile, sizeof g_vkr.subpassFile, "%s", named);
    } else if (!rhi_subpass_verdict_path(g_vkr.subpassFile, sizeof g_vkr.subpassFile,
                                         vkr_pipeline_cache_path())) {
        g_vkr.subpassFile[0] = '\0';
    }
    rhi_subpass_verdict_key(g_vkr.subpassKey, sizeof g_vkr.subpassKey, g_vkr.props.vendorID,
                            g_vkr.props.deviceID, g_vkr.props.driverVersion);
    /* GPU timestamps on the game's queue (rhi_init reads them again for
       g_vkr.timestamps after the device is made) */
    bool stamps = false;
    {
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(g_vkr.phys, &qn, NULL);
        VkQueueFamilyProperties *qp = calloc(qn ? qn : 1, sizeof(*qp));
        if (qp) {
            vkGetPhysicalDeviceQueueFamilyProperties(g_vkr.phys, &qn, qp);
            stamps = g_vkr.queueFamily < qn && qp[g_vkr.queueFamily].timestampValidBits > 0 &&
                     g_vkr.props.limits.timestampPeriod > 0.0f;
            free(qp);
        }
    }
    char text[RHI_SUBPASS_VERDICT_MAX], prevWhy[RHI_SUBPASS_VERDICT_MAX];
    const bool haveFile = g_vkr.subpassFile[0] != '\0';
    const RhiSubpassVerdict prev =
        haveFile && ask < 0 && rhi_subpass_verdict_read(g_vkr.subpassFile, text, sizeof text)
            ? rhi_subpass_verdict_parse(text, g_vkr.subpassKey, prevWhy, sizeof prevWhy)
            : RHI_SUBPASS_NONE;
    if (prev == RHI_SUBPASS_NONE) {
        prevWhy[0] = '\0';
    }
    /* the device's class (rhi_subpass_verdict.h: the probe's default this
       release): the device table's SUBPASS_CLASS (rows intel-windows-1.3.215,
       qualcomm and arm; ICO_VK_FAKE_VENDOR names the vendor of the last two
       for the tests' fakes), Qualcomm's where its row holds the passes */
    const int dtClass = rhi_device_subpass_class(g_vkr.devTable, g_vkr.passRowQcom);
    const RhiSubpassClass cls = dtClass == RHI_DT_SUBPASS_INTEL  ? RHI_SUBPASS_CLASS_INTEL
                                : dtClass == RHI_DT_SUBPASS_QCOM ? RHI_SUBPASS_CLASS_QCOM
                                : dtClass == RHI_DT_SUBPASS_ARM  ? RHI_SUBPASS_CLASS_ARM
                                                                 : RHI_SUBPASS_CLASS_OTHER;
    const char *ce = getenv("ICO_VK_SUBPASS_PROBE_CLASS");
    const int classEnv = ce && ce[0] ? (ce[0] != '0' ? 1 : 0) : -1;
    RhiSubpassWrite write = RHI_SUBPASS_WRITE_NOTHING;
    const RhiSubpassDecision d =
        rhi_subpass_decide(ask, g_vkr.subpassRoute, fake, haveFile, stamps, cls, classEnv, prev,
                           prevWhy, g_vkr.subpassWhy, sizeof g_vkr.subpassWhy, &write);
    g_vkr.subpassOffDefault = d == RHI_SUBPASS_OFF_DEFAULT;
    if (write != RHI_SUBPASS_WRITE_NOTHING) {
        char line[RHI_SUBPASS_VERDICT_MAX];
        if (write == RHI_SUBPASS_WRITE_PROBING) {
            (void)rhi_subpass_verdict_line(line, sizeof line, g_vkr.subpassKey, RHI_SUBPASS_PROBING,
                                           "the read's shape on from the device's start");
        } else {
            (void)rhi_subpass_verdict_line(line, sizeof line, g_vkr.subpassKey, RHI_SUBPASS_REFUSED,
                                           "the start that probed it ended before its verdict");
        }
        if (!rhi_subpass_verdict_write(g_vkr.subpassFile, line)) {
            /* a mark that cannot be kept: no probe (an end inside it would
               not be known at the next start) */
            if (write == RHI_SUBPASS_WRITE_PROBING) {
                snprintf(g_vkr.subpassWhy, sizeof g_vkr.subpassWhy,
                         "its probe's mark could not be written to %.200s, so no probe",
                         g_vkr.subpassFile);
                g_vkr.subpassRead = false;
                VKR_LOG("render passes: the subpass read off (%s): a read of a pass's own colour "
                        "ends the pass for a copy (DATE's snapshot)",
                        g_vkr.subpassWhy);
                return;
            }
            VKR_LOG("render passes: the subpass read's verdict could not be written to %s",
                    g_vkr.subpassFile);
        }
    }
    g_vkr.subpassRead = d == RHI_SUBPASS_ON || d == RHI_SUBPASS_PROBE;
    g_vkr.subpassProbe = d == RHI_SUBPASS_PROBE;
    if (g_vkr.subpassRead) {
        VKR_LOG("render passes: the subpass read: a pass of one RGBA8 colour target and a depth "
                "target names its colour as its subpass's input attachment 0, in GENERAL, with "
                "a by-region self-dependency (Vulkan 1.0), so a read of the pass's own colour "
                "(DATE's stencil setup) does not end the pass (%s; device and driver %s)%s",
                g_vkr.subpassWhy, g_vkr.subpassKey,
                g_vkr.legacyWhy ? "; on VkRenderPass objects the driver row or [dev] "
                                  "legacy_passes chose"
                                : "");
    } else {
        VKR_LOG("render passes: the subpass read off%s (%s; device and driver %s): a read of a "
                "pass's own colour ends the pass for a copy (DATE's snapshot)",
                g_vkr.subpassOffDefault ? " by default" : "", g_vkr.subpassWhy, g_vkr.subpassKey);
    }
}

/* At rhi_shutdown: a start that made the read's shape for its probe and
 * never wrote the verdict (the game quit before the self-tests, a tool)
 * takes its mark away, so the next start probes again; after a device loss
 * the mark stays (the next start refuses the read for good) */
static void vkr_subpass_probe_unmark(void)
{
    if (!g_vkr.subpassProbe || g_vkr.deviceLost || !g_vkr.subpassFile[0]) {
        return;
    }
    char text[RHI_SUBPASS_VERDICT_MAX], why[RHI_SUBPASS_VERDICT_MAX];
    if (rhi_subpass_verdict_read(g_vkr.subpassFile, text, sizeof text) &&
        rhi_subpass_verdict_parse(text, g_vkr.subpassKey, why, sizeof why) == RHI_SUBPASS_PROBING) {
        (void)rhi_subpass_verdict_write(g_vkr.subpassFile, NULL);
        VKR_LOG("render passes: the subpass read's probe did not run at this start (no verdict): "
                "its mark taken away, the next start probes");
    }
}

/* What the device offers that the stall diagnostics cannot use today, one
 * line at the device's start (issue 123: whether the compositor can preempt
 * the game's queue, whether the stalls could be placed on the CPU's clock).
 * Read-only queries, nothing enabled: the calibrated time domains (the
 * physical-device query vk_tsclock.c makes before it enables the
 * extension, here whatever the submission wait), the global queue
 * priority extensions and the game's queue family's priorities where the
 * query is offered (VkQueueFamilyGlobalPriorityPropertiesKHR, through the
 * extended queries), and the priority the game's one queue was made at. */
static const char *vkr_domain_word(VkTimeDomainKHR d)
{
    switch (d) {
    case VK_TIME_DOMAIN_DEVICE_KHR:
        return "device";
    case VK_TIME_DOMAIN_CLOCK_MONOTONIC_KHR:
        return "CLOCK_MONOTONIC";
    case VK_TIME_DOMAIN_CLOCK_MONOTONIC_RAW_KHR:
        return "CLOCK_MONOTONIC_RAW";
    case VK_TIME_DOMAIN_QUERY_PERFORMANCE_COUNTER_KHR:
        return "the performance counter";
    default:
        return "another";
    }
}

static const char *vkr_priority_word(VkQueueGlobalPriorityKHR p)
{
    switch (p) {
    case VK_QUEUE_GLOBAL_PRIORITY_LOW_KHR:
        return "low";
    case VK_QUEUE_GLOBAL_PRIORITY_MEDIUM_KHR:
        return "medium";
    case VK_QUEUE_GLOBAL_PRIORITY_HIGH_KHR:
        return "high";
    case VK_QUEUE_GLOBAL_PRIORITY_REALTIME_KHR:
        return "realtime";
    default:
        return "another";
    }
}

static void vkr_offer_line(float queuePriority)
{
    const bool props2 = vkr_has_props2(g_vkr.phys);
    char dom[192] = "not offered";
    const bool calKhr =
        props2 && vkr_device_has_ext(g_vkr.phys, VK_KHR_CALIBRATED_TIMESTAMPS_EXTENSION_NAME);
    const bool calExt =
        props2 && vkr_device_has_ext(g_vkr.phys, VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME);
    if (calKhr || calExt) {
        PFN_vkGetPhysicalDeviceCalibrateableTimeDomainsKHR q =
            (PFN_vkGetPhysicalDeviceCalibrateableTimeDomainsKHR)vkGetInstanceProcAddr(
                g_vkr.instance, calKhr ? "vkGetPhysicalDeviceCalibrateableTimeDomainsKHR"
                                       : "vkGetPhysicalDeviceCalibrateableTimeDomainsEXT");
        VkTimeDomainKHR d[16];
        uint32_t n = 16u;
        const VkResult r = q ? q(g_vkr.phys, &n, d) : VK_ERROR_EXTENSION_NOT_PRESENT;
        if (r == VK_SUCCESS || r == VK_INCOMPLETE) {
            size_t at = (size_t)snprintf(dom, sizeof dom, "%s:", calKhr ? "KHR" : "EXT");
            for (uint32_t i = 0; i < n && at < sizeof dom; i++) {
                at += (size_t)snprintf(dom + at, sizeof dom - at, "%s %s", i ? "," : "",
                                       vkr_domain_word(d[i]));
            }
            if (n == 0) {
                snprintf(dom, sizeof dom, "offered with no domains");
            }
        } else {
            snprintf(dom, sizeof dom, "offered, its domains not readable");
        }
    }
    const bool gpKhr = vkr_device_has_ext(g_vkr.phys, VK_KHR_GLOBAL_PRIORITY_EXTENSION_NAME);
    const bool gpExt = vkr_device_has_ext(g_vkr.phys, VK_EXT_GLOBAL_PRIORITY_EXTENSION_NAME);
    const bool gpQuery =
        vkr_device_has_ext(g_vkr.phys, VK_EXT_GLOBAL_PRIORITY_QUERY_EXTENSION_NAME);
    char fam[160] = "not queried (no priority query offered)";
    /* the core 1.1 call only on a 1.1 device (props2 may be the KHR pair of
       a 1.0 device, where a 1.1 loader still hands out the core pointer) */
    if (props2 && (gpKhr || gpQuery) && vkr_props2_core(g_vkr.phys) &&
        VKR_FUNCTION_AVAILABLE(vkGetPhysicalDeviceQueueFamilyProperties2)) {
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties2(g_vkr.phys, &qn, NULL);
        VkQueueFamilyProperties2 *qp = calloc(qn ? qn : 1, sizeof(*qp));
        VkQueueFamilyGlobalPriorityPropertiesKHR *gp = calloc(qn ? qn : 1, sizeof(*gp));
        if (qp && gp && g_vkr.queueFamily < qn) {
            for (uint32_t i = 0; i < qn; i++) {
                gp[i].sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_GLOBAL_PRIORITY_PROPERTIES_KHR;
                qp[i].sType = VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2;
                qp[i].pNext = &gp[i];
            }
            vkGetPhysicalDeviceQueueFamilyProperties2(g_vkr.phys, &qn, qp);
            const VkQueueFamilyGlobalPriorityPropertiesKHR *g = &gp[g_vkr.queueFamily];
            size_t at = (size_t)snprintf(fam, sizeof fam, "%u:", g->priorityCount);
            for (uint32_t i = 0;
                 i < g->priorityCount && i < VK_MAX_GLOBAL_PRIORITY_SIZE_KHR && at < sizeof fam;
                 i++) {
                at += (size_t)snprintf(fam + at, sizeof fam - at, "%s %s", i ? "," : "",
                                       vkr_priority_word(g->priorities[i]));
            }
        }
        free(qp);
        free(gp);
    }
    const char *gp = gpKhr && gpExt ? "KHR and EXT offered"
                     : gpKhr        ? "KHR offered"
                     : gpExt        ? "EXT offered"
                                    : "not offered";
    /* the means of knowing when a picture reached the screen, for the
       evenness line's next design (rd_even.h): offered or not, nothing
       enabled for them here (the present wait is enabled only with
       ICO_VK_PRESENT_WAIT=1, vkr_create_device) */
    const char *const dt[4] = {"VK_GOOGLE_display_timing", "VK_EXT_present_timing",
                               "VK_KHR_present_id", "VK_KHR_present_wait"};
    bool dtHas[4];
    for (int i = 0; i < 4; i++) {
        dtHas[i] = vkr_device_has_ext(g_vkr.phys, dt[i]);
    }
    VKR_LOG("offered (read only, nothing enabled for it): calibrated time domains %s; global "
            "queue priority %s%s (the game's queue family %u's priorities: %s); the game's one "
            "queue made at priority %.1f with no global priority asked (the driver's default, "
            "medium); display timing: %s %s, %s %s, %s %s, %s %s",
            dom, gp, gpQuery ? ", its query too" : "", g_vkr.queueFamily, fam,
            (double)queuePriority, dt[0], dtHas[0] ? "yes" : "no", dt[1], dtHas[1] ? "yes" : "no",
            dt[2], dtHas[2] ? "yes" : "no", dt[3], dtHas[3] ? "yes" : "no");
    /* the queue's global priority: read only.  v0.11.7 asked high on
       Qualcomm's own driver under Android (issue 123); taken off in v0.11.8
       (issues 215 and 123: the hangs did not change, a tablet slowed down
       around the game, and the Retroid Pocket 6 ended at every start with
       it granted).  No device is asked any more: the line keeps the
       device's offer in the log */
    VKR_LOG("queue priority: the driver's default (medium), not asked: global queue priority %s "
            "(the game's queue family %u's priorities: %s); the game asks no device for a "
            "global priority (the high priority asked on Qualcomm's own driver under Android "
            "taken off, issues 215 and 123)",
            gp, g_vkr.queueFamily, fam);
}

static bool vkr_create_device(void)
{
    bool core13 = vkr_core13(g_vkr.props.apiVersion);
    /* the version the device is used at: no more than the instance's */
    g_vkr.apiVersion = vkr_effective_api(g_vkr.props.apiVersion);
    const bool core12 = g_vkr.apiVersion >= VK_API_VERSION_1_2;
    const char *exts[48];
    uint32_t extCount = 0;
    /* the crash report's breadcrumb counts this device's passes */
    g_vkr.passSeq = 0;
    g_vkr.lastMarker = 0;
    rhi_pass_crumb_reset();
    rhi_cmd_crumb_reset();
    if (g_vkr.surface) {
        exts[extCount++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    }
    g_vkr.fullScreenExclusive = false;
    g_vkr.presentModes2 = NULL;
#ifdef _WIN32
    /* the swapchain's full-screen-exclusive request (vk_swapchain.c,
     * rhi_set_exclusive_fullscreen): the device extension, its instance
     * dependency and the present-mode query that takes the same chain */
    if (g_vkr.surface && g_vkr.surfaceCaps2 &&
        VKR_FUNCTION_AVAILABLE(vkGetPhysicalDeviceSurfaceCapabilities2KHR) &&
        vkr_has_props2(g_vkr.phys) &&
        vkr_device_has_ext(g_vkr.phys, "VK_EXT_full_screen_exclusive")) {
        g_vkr.presentModes2 =
            vkGetInstanceProcAddr(g_vkr.instance, "vkGetPhysicalDeviceSurfacePresentModes2EXT");
        if (g_vkr.presentModes2 != NULL) {
            exts[extCount++] = "VK_EXT_full_screen_exclusive";
            g_vkr.fullScreenExclusive = true;
        }
    }
#endif
    /* render passes: dynamic rendering (core 1.3, VK_KHR_dynamic_rendering
     * below, with on a 1.1 device VK_KHR_create_renderpass2 and
     * VK_KHR_depth_stencil_resolve, which it needs there), or VkRenderPass
     * objects without it (legacyPasses) */
    const bool core11 = g_vkr.apiVersion >= VK_API_VERSION_1_1;
    g_vkr.legacyPasses =
        !core13 &&
        (!core11 || !vkr_device_has_ext(g_vkr.phys, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME));
    vkr_pass_row_apply(); /* the driver row and [dev] legacy_passes */
#if !VKR_LEGACY_PASSES
    if (g_vkr.legacyPasses) {
        VKR_LOG("no dynamic rendering, and this build has no VkRenderPass path");
        return false;
    }
#endif
    if (!core13 && !g_vkr.legacyPasses) {
        exts[extCount++] = VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME;
        if (!core12) {
            exts[extCount++] = VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME;
            exts[extCount++] = VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME;
        }
    }
    /* what is core in Vulkan 1.1, by its KHR name on a 1.0 device (issue
     * 158; vkr_rate_device required VK_KHR_maintenance1): maintenance1 (the
     * negative-height viewport) and maintenance2 when offered (the UINT
     * view's VkImageViewUsageCreateInfo, viewUsage: without it the view
     * keeps the image's usages, vk_resource.c vkr_create_uint_view) */
    g_vkr.viewUsage = true;
    if (!core11) {
        exts[extCount++] = VK_KHR_MAINTENANCE_1_EXTENSION_NAME;
        g_vkr.viewUsage = vkr_device_has_ext(g_vkr.phys, VK_KHR_MAINTENANCE_2_EXTENSION_NAME);
        if (g_vkr.viewUsage) {
            exts[extCount++] = VK_KHR_MAINTENANCE_2_EXTENSION_NAME;
        }
        VKR_LOG("Vulkan 1.0 device: VK_KHR_maintenance1; VK_KHR_maintenance2 %s; extended "
                "queries %s",
                g_vkr.viewUsage ? "yes" : "no (the UINT views keep the image's usages)",
                vkr_has_props2(g_vkr.phys)
                    ? "yes (VK_KHR_get_physical_device_properties2)"
                    : "no (no loader extension: the optional features are off)");
    }
    /* what is core in Vulkan 1.2, by its KHR name on a 1.1 device: the
     * driver properties (vkr_driver_text queried them already) and the
     * image format list of the UINT views (vk_resource.c) when offered; the
     * timeline semaphores below, with the sync */
    g_vkr.formatList =
        core12 || vkr_device_has_ext(g_vkr.phys, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
    if (!core12 && g_vkr.driverProps) {
        exts[extCount++] = VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME;
    }
    if (!core12 && g_vkr.formatList) {
        exts[extCount++] = VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME;
    }
    /* VK_ATTACHMENT_STORE_OP_NONE (a read-only depth's store): core in 1.3;
     * below, on a 1.1 device or one without dynamic rendering (the
     * VkRenderPass path), the first of the KHR, EXT and QCOM extensions
     * offered.  A 1.2 device with dynamic rendering keeps its extensions as
     * they were (the read-only depth stores, vk_cmd.c) */
    g_vkr.storeOpNone = core13;
    if (!core13 && (!core12 || g_vkr.legacyPasses)) {
        static const char *const storeNone[] = {
            VK_KHR_LOAD_STORE_OP_NONE_EXTENSION_NAME,
            VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME,
            VK_QCOM_RENDER_PASS_STORE_OPS_EXTENSION_NAME,
        };
        for (size_t i = 0; i < sizeof storeNone / sizeof storeNone[0] && !g_vkr.storeOpNone; i++) {
            if (vkr_device_has_ext(g_vkr.phys, storeNone[i])) {
                exts[extCount++] = storeNone[i];
                g_vkr.storeOpNone = true;
            }
        }
    }
    /* VK_ATTACHMENT_LOAD_OP_NONE (a read-only pass's stencil neither loaded
     * nor stored, rhi.h RhiDepthAttachment.stencilUntouched): VK_KHR or
     * VK_EXT_load_store_op_none (enabled here unless the store op's choice
     * above enabled it; VK_QCOM_render_pass_store_ops has the store op
     * alone).  Core in Vulkan 1.4, but the instance is created at 1.3 at
     * most (s_instanceApi), so a 1.4 device's core form is not this
     * program's to use: the validation layer refuses the op without the
     * extension (Mesa 25.2's lavapipe, Vulkan 1.4.318).  Core only on an
     * instance of 1.4, should one be created */
    g_vkr.loadOpNone = false;
    const char *loadNoneHow = NULL;
    {
        static const char *const loadNone[] = {
            VK_KHR_LOAD_STORE_OP_NONE_EXTENSION_NAME,
            VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME,
        };
        for (size_t i = 0; i < sizeof loadNone / sizeof loadNone[0] && !g_vkr.loadOpNone; i++) {
            if (!vkr_device_has_ext(g_vkr.phys, loadNone[i])) {
                continue;
            }
            bool listed = false;
            for (uint32_t j = 0; j < extCount; j++) {
                listed = listed || strcmp(exts[j], loadNone[i]) == 0;
            }
            if (!listed) {
                exts[extCount++] = loadNone[i];
            }
            g_vkr.loadOpNone = true;
            loadNoneHow = loadNone[i];
        }
    }
    if (!g_vkr.loadOpNone && s_instanceApi >= VK_API_VERSION_1_4 &&
        g_vkr.apiVersion >= VK_API_VERSION_1_4) {
        g_vkr.loadOpNone = true;
        loadNoneHow = "core 1.4";
    }
    /* the form without it: DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL
     * (Vulkan 1.1, or VK_KHR_maintenance2 on 1.0: viewUsage above), the
     * stencil writable so its load can be DONT_CARE */
    g_vkr.stencilAttachRo = g_vkr.viewUsage;
    VKR_LOG("load op none: %s (a read-only pass's stencil %s)",
            loadNoneHow ? loadNoneHow : "not offered (no VK_KHR or VK_EXT_load_store_op_none)",
            loadNoneHow ? "can be left unloaded and unstored"
            : g_vkr.stencilAttachRo
                ? "can be left unloaded in the layout DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL, "
                  "its contents discarded"
                : "is loaded");
#ifdef ICO_RHI_MOLTENVK
    /* the subset MoltenVK implements, with its features (below) */
    const bool portability = vkr_device_has_ext(g_vkr.phys, "VK_KHR_portability_subset");
    if (portability) {
        exts[extCount++] = "VK_KHR_portability_subset";
    }
#endif

    VkPhysicalDeviceFeatures avail;
    vkGetPhysicalDeviceFeatures(g_vkr.phys, &avail);
    g_vkr.anisotropy = avail.samplerAnisotropy == VK_TRUE;
    /* occlusion queries count samples exactly with it (rhi.h
     * rhi_cmd_begin_occlusion; the replay tool's measurement) */
    g_vkr.occPrecise = avail.occlusionQueryPrecise == VK_TRUE;
    /* whether the device's own counters could split a list's vertex work
     * from its fragment work (issue 179's list 0): read only,
     * nothing enabled, no query made (docs/port/ANDROID_DIAGNOSTICS.md, "The
     * cost counters") */
    VKR_LOG("pipeline statistics: %s (read only, nothing enabled: the vertex and fragment shader "
            "invocations a list are not sampled in this release)",
            avail.pipelineStatisticsQuery == VK_TRUE ? "offered" : "not offered");
    /* ICO_VK_FAKE_NO_DUAL=1 leaves the feature off, as on a device without
     * it (tests: rhi_vk_nodual) */
    /* the depth bounds test (RhiLimits.depthBounds: the shadow volumes'
     * closed groups, port/render/rd_volume_bounds.c), enabled where offered */
    g_vkr.depthBounds = avail.depthBounds == VK_TRUE;
    VKR_LOG("depth bounds: %s", g_vkr.depthBounds ? "offered (enabled)" : "not offered");
    const char *fakeNoDual = getenv("ICO_VK_FAKE_NO_DUAL");
    g_vkr.dualSrcBlend =
        avail.dualSrcBlend == VK_TRUE && !(fakeNoDual && fakeNoDual[0] && fakeNoDual[0] != '0');
    if (!g_vkr.dualSrcBlend) {
        VKR_LOG("no dualSrcBlend%s: blending takes the two-pass fallback",
                avail.dualSrcBlend == VK_TRUE ? " (ICO_VK_FAKE_NO_DUAL)" : "");
    }
    /* vertex shaders that store (rhi.h RhiLimits.vertexStores: the VU
     * record written by the pre-pass's vertex shaders, port/render/
     * rd_vu_record.c), enabled where offered; ICO_VK_FAKE_NO_VERTEX_STORES=1
     * leaves it off, as on a device without it (tests:
     * rd_vuprepass_selftest_nostores_fallback) */
    {
        const char *noVs = getenv("ICO_VK_FAKE_NO_VERTEX_STORES");
        const bool fakeNoVs = noVs && noVs[0] && noVs[0] != '0';
        g_vkr.vertexStores = avail.vertexPipelineStoresAndAtomics == VK_TRUE && !fakeNoVs;
        if (!g_vkr.vertexStores) {
            /* the renderer decides how the record is stored instead (by
             * compute dispatches where they pass its self-test, else drawn
             * into render targets and copied) and says so on its own "VU
             * pre-pass" and "VU record" lines: the backend's line said the
             * render targets even where compute was then used (issue 179's
             * v0.11.7 log, :45 against :140) */
            VKR_LOG("no vertexPipelineStoresAndAtomics%s: the VU record is not stored by the "
                    "vertex shaders (the renderer's VU record line says how it is stored)",
                    avail.vertexPipelineStoresAndAtomics == VK_TRUE
                        ? " (ICO_VK_FAKE_NO_VERTEX_STORES)"
                        : "");
        }
    }
    /* multisampling: a fragment shader reading SV_SampleIndex (the per-sample
     * fog) needs sampleRateShading; ICO_VK_FAKE_NO_MSAA=1 reports single
     * sampling only (tests) */
    {
        const char *noMs = getenv("ICO_VK_FAKE_NO_MSAA");
        g_vkr.sampleRate = avail.sampleRateShading == VK_TRUE;
        g_vkr.msaaCounts = noMs && noMs[0] && noMs[0] != '0' ? 1u : vkr_msaa_counts();
    }
    /* texture packs: BC1/2/3/7 come with textureCompressionBC (every
     * desktop GPU, the Deck, lavapipe); the formats' sampled and copy
     * features are checked too, so bcTextures promises what it says */
    g_vkr.bc = avail.textureCompressionBC == VK_TRUE;
    g_vkr.fullDrawIndex = avail.fullDrawIndexUint32 == VK_TRUE && g_vkr.fakeLimits == NULL;
    for (int f = RHI_FMT_BC1_UNORM; g_vkr.bc && f <= RHI_FMT_BC7_UNORM; f++) {
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(g_vkr.phys, vkr_vk_format((RhiFormat)f), &fp);
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                          VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                                          VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        g_vkr.bc = (fp.optimalTilingFeatures & need) == need;
    }

    /* the destination read (RhiLimits.fragmentInterlock,
     * rasterOrderAttachment; rd's exact GS blend, port/render/rd_dst_read.c):
     *   interlock    VK_EXT_fragment_shader_interlock's
     *                fragmentShaderPixelInterlock, fragmentStoresAndAtomics
     *                and RGBA8_UNORM storage images (a required format);
     *   rasterOrder  rasterizationOrderColorAttachmentAccess
     *                (VK_EXT_ or VK_ARM_rasterization_order_attachment_access,
     *                the same structure) and VK_KHR_dynamic_rendering_local_read
     *                (input attachments under dynamic rendering).
     * Local read itself (RhiLimits.localRead: a pass's own attachments read
     * as input attachments) is enabled wherever the device offers it,
     * whatever the destination read: VK_KHR_dynamic_rendering_local_read, or
     * on a Vulkan 1.4 device without the extension
     * VkPhysicalDeviceVulkan14Features.dynamicRenderingLocalRead (core; the
     * effective version is capped by the instance's, s_instanceApi).
     * ICO_VK_FAKE_NO_DST=1 leaves both off, as on a device without them.
     * The attachment read is not offered on Qualcomm's own driver (below;
     * RhiLimits.rasterOrderOff). */
    VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT qInterlock = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT};
    VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT qOrder = {
        .sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT};
    VkPhysicalDeviceDynamicRenderingLocalReadFeaturesKHR qLocal = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_LOCAL_READ_FEATURES_KHR};
    {
        const char *noDst = getenv("ICO_VK_FAKE_NO_DST");
        const bool fake = noDst && noDst[0] && noDst[0] != '0';
        /* ICO_VK_FAKE_NO_INTERLOCK=1 leaves the interlock alone off (the
         * attachment read kept): the blend self-test's ctests were written
         * for a lavapipe without it, and Mesa 25.2 gained it */
        const char *noIl = getenv("ICO_VK_FAKE_NO_INTERLOCK");
        const bool fakeNoInterlock = noIl && noIl[0] && noIl[0] != '0';
        const bool extInterlock =
            vkr_device_has_ext(g_vkr.phys, VK_EXT_FRAGMENT_SHADER_INTERLOCK_EXTENSION_NAME);
        const bool extOrder = vkr_device_has_ext(
            g_vkr.phys, VK_EXT_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME);
        const bool extOrderArm =
            !extOrder &&
            vkr_device_has_ext(g_vkr.phys,
                               VK_ARM_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME);
        /* local read needs Vulkan 1.3 (VK_KHR_dynamic_rendering_local_read
         * depends on it): never under ICO_VK_FAKE_API, whose device is 1.1,
         * and never on the VkRenderPass path (the driver row or [dev]
         * legacy_passes on a device that has dynamic rendering: the read is
         * dynamic rendering's) */
        const bool extLocal =
            (g_vkr.fakeApi == NULL || g_vkr.apiVersion >= VK_API_VERSION_1_3) &&
            !g_vkr.legacyPasses &&
            vkr_device_has_ext(g_vkr.phys, VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME);
        const bool core14 =
            !extLocal && !g_vkr.legacyPasses && g_vkr.apiVersion >= VK_API_VERSION_1_4;
        VkPhysicalDeviceVulkan14Features q14 = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES};
        void *chain = NULL;
        if (extInterlock) {
            qInterlock.pNext = chain;
            chain = &qInterlock;
        }
        if (extOrder || extOrderArm) {
            qOrder.pNext = chain;
            chain = &qOrder;
        }
        if (extLocal) {
            qLocal.pNext = chain;
            chain = &qLocal;
        }
        if (core14) {
            q14.pNext = chain;
            chain = &q14;
        }
        if (chain) {
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                           .pNext = chain};
            vkr_features2(g_vkr.phys, &q);
        }
        g_vkr.interlock = !fake && !fakeNoInterlock && extInterlock &&
                          qInterlock.fragmentShaderPixelInterlock &&
                          avail.fragmentStoresAndAtomics == VK_TRUE &&
                          vkr_format_ok(g_vkr.phys, VK_FORMAT_R8G8B8A8_UNORM,
                                        VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT);
        const bool hasOrder = !fake && !g_vkr.fakeMoltenvk && (extOrder || extOrderArm) &&
                              qOrder.rasterizationOrderColorAttachmentAccess && extLocal &&
                              qLocal.dynamicRenderingLocalRead;
        /* Qualcomm's own Adreno driver has the read but returns wrong
         * destination colours through it (issue 89, Adreno 830 on driver
         * 512.800.72: white around the leaves' clear texels, the title
         * washed out, the menus white on white; the same frames are right
         * on lavapipe through the same path, 0 validation errors): not
         * offered there, so the renderer's blend self-test starts from the
         * next path.  ICO_VK_FAKE_ADRENO=1 takes this branch on any device;
         * ICO_VK_ATTACHMENT_READ=1 ([dev] attachment_read) offers it anyway */
        const bool fakeAdreno = g_vkr.devFakes.adreno != 0;
        const char *askRead = getenv("ICO_VK_ATTACHMENT_READ");
        const bool forceRead = askRead && askRead[0] && askRead[0] != '0';
        /* the device table's ATTACHMENT_READ_OFF (row qualcomm: Qualcomm's
           own driver by its id; the fake on any device) */
        const bool qualcomm = g_vkr.devTable->value[RHI_DC_ATTACHMENT_READ_OFF] != 0;
        g_vkr.rasterOrderOff[0] = '\0';
        if (hasOrder && qualcomm && !forceRead) {
            snprintf(g_vkr.rasterOrderOff, sizeof g_vkr.rasterOrderOff,
                     "attachment read off: Qualcomm driver %s",
                     fakeAdreno ? "(ICO_VK_FAKE_ADRENO)" : g_vkr.driverVersion);
        }
        g_vkr.rasterOrder = hasOrder && g_vkr.rasterOrderOff[0] == '\0';
        /* local read whenever offered (the attachment read needs it, the
         * interlock's barriers between draws use it, vk_cmd.c
         * vkr_dst_order, and the renderer's profile reads it,
         * port/render/rd_profile.c); ICO_VK_FAKE_NO_DST leaves it off too */
        g_vkr.localRead = !fake && ((extLocal && qLocal.dynamicRenderingLocalRead) ||
                                    (core14 && q14.dynamicRenderingLocalRead));
        /* the interlock and the rasterization-order access order a
         * destination read after the pass's earlier draws, so no barrier
         * is needed between them; the validation layer's synchronisation
         * checks model neither, so under it (and with
         * ICO_VK_STORAGE_BARRIERS=1) vkr_dst_order puts a by-region barrier
         * before such a draw */
        {
            const char *sb = getenv("ICO_VK_STORAGE_BARRIERS");
            g_vkr.storageBarriers = g_vkr.localRead && (g_vkr.rasterOrder || g_vkr.interlock) &&
                                    (g_vkr.validationOn || (sb && sb[0] && sb[0] != '0'));
        }
        const char *localSay = !g_vkr.localRead ? "no" : extLocal ? "yes" : "yes (Vulkan 1.4)";
        if (g_vkr.rasterOrderOff[0]) {
            VKR_LOG("destination read: interlock %s, rasterization-order attachment read off on "
                    "this driver (Qualcomm driver %s%s: wrong results on Adreno; "
                    "ICO_VK_ATTACHMENT_READ=1 tries it); local read %s",
                    g_vkr.interlock ? "yes" : "no", g_vkr.driverVersion,
                    fakeAdreno ? ", ICO_VK_FAKE_ADRENO" : "", localSay);
        } else {
            VKR_LOG("destination read: interlock %s, rasterization-order attachment read %s%s%s; "
                    "local read %s",
                    g_vkr.interlock ? "yes" : "no", g_vkr.rasterOrder ? "yes" : "no",
                    fake              ? " (ICO_VK_FAKE_NO_DST)"
                    : fakeNoInterlock ? " (ICO_VK_FAKE_NO_INTERLOCK)"
                                      : "",
                    hasOrder && qualcomm ? " (Qualcomm driver: ICO_VK_ATTACHMENT_READ=1)" : "",
                    localSay);
        }
        /* only what is used is enabled; the queries' structures become the
         * enables, everything else in them off */
        memset(&qInterlock, 0, sizeof(qInterlock));
        qInterlock.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT;
        qInterlock.fragmentShaderPixelInterlock = VK_TRUE;
        memset(&qOrder, 0, sizeof(qOrder));
        qOrder.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT;
        qOrder.rasterizationOrderColorAttachmentAccess = VK_TRUE;
        memset(&qLocal, 0, sizeof(qLocal));
        qLocal.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_LOCAL_READ_FEATURES_KHR;
        qLocal.dynamicRenderingLocalRead = VK_TRUE;
        if (g_vkr.interlock) {
            exts[extCount++] = VK_EXT_FRAGMENT_SHADER_INTERLOCK_EXTENSION_NAME;
        }
        if (g_vkr.rasterOrder) {
            exts[extCount++] = extOrder
                                   ? VK_EXT_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME
                                   : VK_ARM_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_EXTENSION_NAME;
        }
        if (g_vkr.localRead && extLocal) {
            /* core on a 1.4 device without it: the feature structure alone */
            exts[extCount++] = VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME;
        }
    }
    vkr_subpass_read_decide();

    /* the display's timing of presents (rhi_present_timing): VK_KHR_present_id
     * and VK_KHR_present_wait on a window, with SDL for the thread that
     * waits on each present (vk_swapchain.c).  Only when asked for
     * (opt-in with ICO_VK_PRESENT_WAIT=1, vkr_present_wait_wanted): when
     * they were used whenever the driver offered them, they left the
     * screen with nothing usable on an RTX 3090 under Windows with
     * presents in mailbox mode at 120/144/240 and under the vsync lock.  Nothing is queried or enabled otherwise
     * (docs/port/RHI.md, "Vulkan"). */
    VkPhysicalDevicePresentIdFeaturesKHR qPid = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
    VkPhysicalDevicePresentWaitFeaturesKHR qPw = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
    g_vkr.presentWait = false;
    if (g_vkr.surface) {
        const char *asked = getenv("ICO_VK_PRESENT_WAIT");
#ifdef ICO_RHI_HAVE_SDL
        const bool canThread = true;
#else
        const bool canThread = false;
#endif
        bool offered = false;
        if (vkr_present_wait_wanted(true, asked, canThread) &&
            vkr_device_has_ext(g_vkr.phys, VK_KHR_PRESENT_ID_EXTENSION_NAME) &&
            vkr_device_has_ext(g_vkr.phys, VK_KHR_PRESENT_WAIT_EXTENSION_NAME)) {
            qPid.pNext = &qPw;
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                           .pNext = &qPid};
            vkr_features2(g_vkr.phys, &q);
            offered = qPid.presentId && qPw.presentWait;
        }
        g_vkr.presentWait = vkr_present_wait_wanted(offered, asked, canThread);
        if (vkr_present_wait_fake()) {
            /* a test's stand-in: the thread without the extensions */
            g_vkr.presentWait = false;
            g_vkr.presentWaitFake = true;
            g_vkr.waitForPresent = vkr_present_wait_fake();
            VKR_LOG("display timing (present wait): on (a test's stand-in)");
        } else if (!vkr_present_wait_wanted(true, asked, canThread)) {
            VKR_LOG("display timing (present wait): off (ICO_VK_PRESENT_WAIT=1 tries it)");
        } else {
            VKR_LOG("display timing (present wait): %s",
                    g_vkr.presentWait ? "on (ICO_VK_PRESENT_WAIT=1)" : "asked for, not offered");
        }
        qPid.pNext = NULL;
        qPid.presentId = VK_TRUE;
        qPw.pNext = NULL;
        qPw.presentWait = VK_TRUE;
        if (g_vkr.presentWait) {
            exts[extCount++] = VK_KHR_PRESENT_ID_EXTENSION_NAME;
            exts[extCount++] = VK_KHR_PRESENT_WAIT_EXTENSION_NAME;
        }
    }
    /* the display's times of past presents read back (vk_glass.c): read
       only, every device that offers VK_GOOGLE_display_timing on a window */
    vkr_glass_device_exts(vkr_device_has_ext(g_vkr.phys, VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME),
                          g_vkr.surface != VK_NULL_HANDLE, exts, &extCount);

    /* VK_PRESENT_MODE_FIFO_LATEST_READY (VK_EXT_present_mode_fifo_latest_ready):
     * opt-in with ICO_VK_FIFO_LATEST_READY=1 (vkr_choose_present_mode takes it
     * where FIFO would be taken, so a present never waits for the display
     * and nothing tears); unverified on hardware, so never on by itself */
    VkPhysicalDevicePresentModeFifoLatestReadyFeaturesEXT qLatest = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_MODE_FIFO_LATEST_READY_FEATURES_EXT};
    g_vkr.fifoLatestReady = false;
    if (g_vkr.surface) {
        const char *asked = getenv("ICO_VK_FIFO_LATEST_READY");
        const bool wanted = asked != NULL && asked[0] != '\0' && strcmp(asked, "0") != 0;

        if (wanted &&
            vkr_device_has_ext(g_vkr.phys, VK_EXT_PRESENT_MODE_FIFO_LATEST_READY_EXTENSION_NAME)) {
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                           .pNext = &qLatest};
            vkr_features2(g_vkr.phys, &q);
            g_vkr.fifoLatestReady = qLatest.presentModeFifoLatestReady != 0;
        }
        if (wanted) {
            VKR_LOG("present mode fifo latest ready: %s", g_vkr.fifoLatestReady
                                                              ? "on (ICO_VK_FIFO_LATEST_READY=1)"
                                                              : "asked for, not offered");
        }
        qLatest.pNext = NULL;
        qLatest.presentModeFifoLatestReady = VK_TRUE;
        if (g_vkr.fifoLatestReady) {
            exts[extCount++] = VK_EXT_PRESENT_MODE_FIFO_LATEST_READY_EXTENSION_NAME;
        }
    }

    /* GPU loss diagnostics (VkrState): the fault report whenever offered;
     * robust access under gpu_robust (off by default everywhere);
     * checkpoints and the address binding report under gpu_checkpoints.
     * Queried, then the queries' structures become the enables with only
     * what is used on. */
    VkPhysicalDeviceFaultFeaturesEXT qFault = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT};
    VkPhysicalDeviceRobustness2FeaturesEXT qRobust2 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT};
    VkPhysicalDeviceAddressBindingReportFeaturesEXT qBind = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ADDRESS_BINDING_REPORT_FEATURES_EXT};
    VkPhysicalDevicePipelineRobustnessFeaturesEXT qPipeRob = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT};
    {
        /* robust access: off by default on every platform.  Android had it
         * on, because a Mali GPU reads storage buffers through plain
         * pointers and an out-of-range read lost the device (issue 95); that
         * read is gone since the VU index values are dense (marks in the
         * stream), and the bounds checks cost every StructuredBuffer read of
         * the VU path.  gpu_robust = true turns it on (ico-pc.ini [dev],
         * exported as ICO_GPU_ROBUST=1; the loss order's robust step,
         * port/platform/startup_retry.h, exports it for its run).  Wherever robust access is on,
         * VK_EXT_robustness2's robustBufferAccess2 and robustImageAccess2 go
         * with it when the device offers them (reads past a range give zero,
         * on every descriptor kind); nullDescriptor only when gpu_robust
         * asks */
        const int robustSaid = (VKR_D179_ROBUST(), vkr_env_switch("ICO_GPU_ROBUST"));
        const bool robustDefault = false;
        const bool wantRobust = robustSaid >= 0 ? robustSaid == 1 : robustDefault;
        const bool wantCheck = vkr_env_on("ICO_GPU_CHECKPOINTS");
        const bool extFault = vkr_device_has_ext(g_vkr.phys, VK_EXT_DEVICE_FAULT_EXTENSION_NAME);
        const bool extRobust2 =
            wantRobust && vkr_device_has_ext(g_vkr.phys, VK_EXT_ROBUSTNESS_2_EXTENSION_NAME);
        const bool extBind =
            wantCheck && s_debugUtilsExt &&
            vkr_device_has_ext(g_vkr.phys, VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME);
        const bool extCheck =
            wantCheck && vkr_has_props2(g_vkr.phys) &&
            vkr_device_has_ext(g_vkr.phys, VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME);
        /* with robust access on, VK_EXT_pipeline_robustness where offered
         * and the skin check can run: the check's variant turns the uniform
         * reads' robustness off on its probe pipeline alone (issue 163);
         * nothing else uses it.  The check is on by default only on an
         * Adreno (vendor 0x5143, port/render/rd_vu_skin_check.c), or where
         * ICO_RD_VU_SKIN_CHECK ([dev] vu_skin_check) turns it on ("2" too):
         * any other device is made as before the check */
        const char *skinEnv = getenv("ICO_RD_VU_SKIN_CHECK");
        const bool skinCheck = skinEnv && skinEnv[0]
                                   ? vkr_env_on("ICO_RD_VU_SKIN_CHECK") || strcmp(skinEnv, "2") == 0
                                   : g_vkr.devTable->value[RHI_DC_PIPE_ROBUST_ASK] != 0;
        const bool extPipeRob =
            wantRobust && skinCheck &&
            vkr_device_has_ext(g_vkr.phys, VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME);
        void *chain = NULL;
        if (extPipeRob) {
            qPipeRob.pNext = chain;
            chain = &qPipeRob;
        }
        if (extFault) {
            qFault.pNext = chain;
            chain = &qFault;
        }
        if (extRobust2) {
            qRobust2.pNext = chain;
            chain = &qRobust2;
        }
        if (extBind) {
            qBind.pNext = chain;
            chain = &qBind;
        }
        if (chain) {
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                           .pNext = chain};
            vkr_features2(g_vkr.phys, &q);
        }
        g_vkr.deviceFault = extFault && qFault.deviceFault;
        g_vkr.robust = wantRobust && avail.robustBufferAccess == VK_TRUE;
        const bool buffer2 = g_vkr.robust && extRobust2 && qRobust2.robustBufferAccess2;
        const bool image2 = g_vkr.robust && extRobust2 && qRobust2.robustImageAccess2;
        const bool nullDesc =
            g_vkr.robust && extRobust2 && robustSaid == 1 && qRobust2.nullDescriptor;
        g_vkr.robust2 = buffer2 || image2 || nullDesc;
        g_vkr.pipeRobust = g_vkr.robust && extPipeRob && qPipeRob.pipelineRobustness;
        memset(&qPipeRob, 0, sizeof(qPipeRob));
        qPipeRob.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT;
        qPipeRob.pipelineRobustness = VK_TRUE;
        g_vkr.addressReport = extBind && qBind.reportAddressBinding;
        g_vkr.checkpoints = extCheck;
        memset(&qFault, 0, sizeof(qFault));
        qFault.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT;
        qFault.deviceFault = VK_TRUE;
        memset(&qRobust2, 0, sizeof(qRobust2));
        qRobust2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT;
        qRobust2.robustBufferAccess2 = buffer2 ? VK_TRUE : VK_FALSE;
        qRobust2.robustImageAccess2 = image2 ? VK_TRUE : VK_FALSE;
        qRobust2.nullDescriptor = nullDesc ? VK_TRUE : VK_FALSE;
        memset(&qBind, 0, sizeof(qBind));
        qBind.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ADDRESS_BINDING_REPORT_FEATURES_EXT;
        qBind.reportAddressBinding = VK_TRUE;
        if (g_vkr.deviceFault) {
            exts[extCount++] = VK_EXT_DEVICE_FAULT_EXTENSION_NAME;
        }
        if (g_vkr.robust2) {
            exts[extCount++] = VK_EXT_ROBUSTNESS_2_EXTENSION_NAME;
        }
        if (g_vkr.pipeRobust) {
            exts[extCount++] = VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME;
        }
        if (g_vkr.addressReport) {
            exts[extCount++] = VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME;
        }
        if (g_vkr.checkpoints) {
            exts[extCount++] = VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME;
        }
        {
            /* calibrated timestamps where offered with the device's and the
             * CPU's time domains (vk_tsclock.c: a stalled replay's stamps
             * on the CPU's clock, issue 123) */
            /* (both need VK_KHR_get_physical_device_properties2 or 1.1) */
            const bool props2 = vkr_has_props2(g_vkr.phys);
            const char *calib = vkr_tsclock_pick(
                props2 &&
                    vkr_device_has_ext(g_vkr.phys, VK_KHR_CALIBRATED_TIMESTAMPS_EXTENSION_NAME),
                props2 &&
                    vkr_device_has_ext(g_vkr.phys, VK_EXT_CALIBRATED_TIMESTAMPS_EXTENSION_NAME));
            if (calib != NULL) {
                exts[extCount++] = calib;
            }
        }
        /* VK_EXT_memory_budget where offered: the device-local heaps'
         * budget and use for rhi_get_stats (videoMem*, as Direct3D's
         * adapter memory), read by the start-up's allocations
         * (rd_vu_rec_early.c: half of what is free) and the window's video
         * memory lines; a query only, nothing drawn or allocated
         * differently.  Not on a tile-based phone GPU (the device table's
         * MEMORY_BUDGET_OFF, row tile-phone), whose device is made as before
         * and whose free memory is the system's own measure (Android's
         * MemAvailable, window_pipe_finish.c) */
        g_vkr.memBudget =
            !g_vkr.devTable->value[RHI_DC_MEMORY_BUDGET_OFF] && vkr_props2_core(g_vkr.phys) &&
            VKR_FUNCTION_AVAILABLE(vkGetPhysicalDeviceMemoryProperties2) &&
            vkr_device_has_ext(g_vkr.phys, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) && extCount < 47u;
        if (g_vkr.memBudget) {
            exts[extCount++] = VK_EXT_MEMORY_BUDGET_EXTENSION_NAME;
        }
        /* what is on, and whether gpu_robust named it or it is the
           platform's default */
        char robustSay[160];
        /* the loss order's robust step, or the next start after a loss on
           Android: the window sets ICO_GPU_ROBUST_AFTER_LOSS=1 for the
           run (it forgets ICO_STARTUP_RETRY before the device is made) */
        const char *retry = getenv("ICO_STARTUP_RETRY");
        const bool robustRetry = (retry != NULL && strncmp(retry, "robust:", 7) == 0) ||
                                 vkr_env_on("ICO_GPU_ROBUST_AFTER_LOSS");
        if (!g_vkr.robust) {
            snprintf(robustSay, sizeof robustSay, "%s",
                     wantRobust        ? "asked for, not offered"
                     : robustSaid == 0 ? "off (gpu_robust)"
                                       : "off (the default; gpu_robust = true turns it on)");
        } else {
            snprintf(robustSay, sizeof robustSay, "on, buffers%s%s%s (%s)",
                     buffer2 ? " (robustness2)" : "", image2 ? " and images (robustness2)" : "",
                     nullDesc ? ", null descriptors" : "",
                     robustRetry       ? "the restart after the graphics card stopped responding"
                     : robustSaid == 1 ? "gpu_robust"
                                       : "the default");
        }
        snprintf(s_robustText, sizeof s_robustText, "%s", robustSay);
        s_robustDefaultOff = !g_vkr.robust && !wantRobust && robustSaid != 0;
        /* the host's GPU hang limit (port/platform/gpu_hang.h; main_host.c
           sets ICO_GPU_HANG_LIMIT before the window opens): one wait for
           the GPU that long ends the run as a GPU hang */
        const char *hangEnv = getenv("ICO_GPU_HANG_LIMIT");
        char hangSay[48];
        if (hangEnv == NULL || hangEnv[0] == '\0') {
            snprintf(hangSay, sizeof hangSay, "not set (the watchdog's own limits)");
        } else if (strtod(hangEnv, NULL) <= 0.0) {
            snprintf(hangSay, sizeof hangSay, "off (watchdog = 0)");
        } else {
            snprintf(hangSay, sizeof hangSay, "%.0f s", strtod(hangEnv, NULL));
        }
        VKR_LOG("loss diagnostics: fault report %s; checkpoints %s; resource addresses %s; robust "
                "access %s; hang limit %s",
                g_vkr.deviceFault ? "on" : "not offered",
                g_vkr.checkpoints ? "on (gpu_checkpoints)"
                : wantCheck       ? "asked for, not offered"
                                  : "off",
                g_vkr.addressReport ? "on (gpu_checkpoints)"
                : wantCheck         ? "asked for, not offered"
                                    : "off",
                robustSay, hangSay);
    }

    /* The dynamic state (RhiLimits.dynamicDepth, dynamicBlend; rd's
     * pipelines leave the depth test, write and compare and the blend to the
     * draw, docs/port/RHI.md "Dynamic state"):
     *   depth  Vulkan 1.3 (VK_EXT_extended_dynamic_state is core there, its
     *          states with no feature bit), or the extension's
     *          extendedDynamicState on a 1.2 device;
     *   blend  VK_EXT_extended_dynamic_state3 with
     *          extendedDynamicState3ColorBlendEnable,
     *          extendedDynamicState3ColorBlendEquation and
     *          extendedDynamicState3ColorWriteMask, only those enabled.
     * ICO_VK_FAKE_NO_DYNAMIC=1 leaves both off, =blend the blend alone (the
     * A/B of the same frames with every state static); [dev] dynamic_state =
     * false or depth exports it (host_config.c dev_env), so the line names
     * the setting with the variable. */
    VkPhysicalDeviceExtendedDynamicStateFeaturesEXT qEds = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT};
    VkPhysicalDeviceExtendedDynamicState3FeaturesEXT qEds3 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT};
    bool edsExt = false;
    {
        const char *fakeDyn = getenv("ICO_VK_FAKE_NO_DYNAMIC");
        const bool fakeBlendOnly = fakeDyn && strcmp(fakeDyn, "blend") == 0;
        const bool fakeAll = fakeDyn && fakeDyn[0] && fakeDyn[0] != '0' && !fakeBlendOnly;
        const bool fakeBlend = fakeAll || fakeBlendOnly;
        /* off by default on a tile-based GPU: a PowerVR phone's pictures shook
         * between two ticks with it on and were steady with it off (the
         * replay is byte-identical on lavapipe either way, so it is the
         * driver's handling); [dev] dynamic_state = true (exported as
         * ICO_VK_FAKE_NO_DYNAMIC=0) turns it on there */
        /* the device table's DYNAMIC_STATE_OFF (row tiler: the tile-based
           vendors, every Android GPU) */
        const bool tilerDevice = g_vkr.devTable->value[RHI_DC_DYNAMIC_STATE_OFF] != 0;
        const bool forcedOn = fakeDyn && strcmp(fakeDyn, "0") == 0;
        const bool tilerOff = tilerDevice && !forcedOn && !fakeAll;
        const bool hasEds =
            !core13 && vkr_device_has_ext(g_vkr.phys, VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME);
        const bool hasEds3 =
            vkr_device_has_ext(g_vkr.phys, VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME);
        void *chain = NULL;
        if (hasEds) {
            qEds.pNext = chain;
            chain = &qEds;
        }
        if (hasEds3) {
            qEds3.pNext = chain;
            chain = &qEds3;
        }
        if (chain) {
            VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                           .pNext = chain};
            vkr_features2(g_vkr.phys, &q);
        }
        edsExt = !fakeAll && hasEds && qEds.extendedDynamicState;
        g_vkr.dynDepth = !fakeAll && !tilerOff && (core13 || edsExt);
        const bool eds3 = hasEds3 && qEds3.extendedDynamicState3ColorBlendEnable &&
                          qEds3.extendedDynamicState3ColorBlendEquation &&
                          qEds3.extendedDynamicState3ColorWriteMask;
        g_vkr.dynBlend = !fakeBlend && !tilerOff && eds3;
        /* what the driver offers, said whatever the table decided (a
           tile-based GPU's line named the table's row alone, so a log could
           not tell whether turning it on was possible at all) */
        const bool depthOffered = core13 || (hasEds && qEds.extendedDynamicState);
        const char *depthSay =
            g_vkr.dynDepth ? (core13 ? "yes (Vulkan 1.3)" : "yes (VK_EXT_extended_dynamic_state)")
            : fakeAll      ? "no ([dev] dynamic_state = false, ICO_VK_FAKE_NO_DYNAMIC=1)"
            : tilerOff && depthOffered
                ? "no (tile-based GPU; the driver offers it, Vulkan 1.3 or "
                  "VK_EXT_extended_dynamic_state; [dev] dynamic_state = true turns it on)"
            : tilerOff ? "no (tile-based GPU; the driver does not offer it: no Vulkan 1.3, no "
                         "VK_EXT_extended_dynamic_state with its feature)"
            : hasEds   ? "no (VK_EXT_extended_dynamic_state without its feature)"
                       : "no (not offered: no Vulkan 1.3, no VK_EXT_extended_dynamic_state)";
        const char *blendSay = g_vkr.dynBlend      ? "yes (VK_EXT_extended_dynamic_state3)"
                               : fakeBlend && eds3 ? (fakeAll ? "no ([dev] dynamic_state = false, "
                                                                "ICO_VK_FAKE_NO_DYNAMIC=1)"
                                                              : "no ([dev] dynamic_state = depth, "
                                                                "ICO_VK_FAKE_NO_DYNAMIC=blend)")
                               : tilerOff && eds3
                                   ? "no (tile-based GPU; [dev] dynamic_state = true turns it on)"
                               : hasEds3 ? "no (VK_EXT_extended_dynamic_state3 without the three "
                                           "features)"
                                         : "no";
        VKR_LOG("dynamic state: depth test, write and compare %s; blend enable, equation and "
                "write mask %s",
                depthSay, blendSay);
        VKR_LOG("bind cache: %s", rhi_bind_cache_words());
        VKR_LOG("descriptor sets bound together: %s", rhi_bind_join_words());
        memset(&qEds, 0, sizeof(qEds));
        qEds.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT;
        qEds.extendedDynamicState = VK_TRUE;
        memset(&qEds3, 0, sizeof(qEds3));
        qEds3.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT;
        qEds3.extendedDynamicState3ColorBlendEnable = VK_TRUE;
        qEds3.extendedDynamicState3ColorBlendEquation = VK_TRUE;
        qEds3.extendedDynamicState3ColorWriteMask = VK_TRUE;
        if (g_vkr.dynDepth && edsExt) {
            exts[extCount++] = VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME;
        }
        if (g_vkr.dynBlend) {
            exts[extCount++] = VK_EXT_EXTENDED_DYNAMIC_STATE_3_EXTENSION_NAME;
        }
    }

    /* External compute's device extensions (rhi_native.h; docs/port/RHI.md
     * "Native handles for external compute").  The FidelityFX Vulkan backend
     * (programs built with ICO_FFX) reads the device's extension LIST, not
     * what was enabled, and calls the entry points of what it finds: a
     * listed VK_KHR_dedicated_allocation left off made it call a NULL
     * vkGetBufferMemoryRequirements2KHR.  So on a Vulkan 1.2 device every
     * extension it acts on is enabled when listed, with the feature it uses:
     * shader_float16_int8 (shaderFloat16, through Vulkan12Features, and
     * the base feature shaderInt16: the upscaler's 16-bit shader
     * permutations, chosen whenever the listed extension reports
     * shaderFloat16, declare the Int16 capability too),
     * subgroup_size_control (subgroupSizeControl), synchronization2,
     * descriptor_indexing (shaderStorageBufferArrayNonUniformIndexing,
     * Vulkan12Features), dedicated_allocation with
     * get_memory_requirements2, AMD_buffer_marker and
     * AMD_device_coherent_memory (deviceCoherentMemory).  The list is the
     * driver's own (not ICO_VK_FAKE_API's shortened one): the backend sees it.
     * The RHI's own pipelines use none of them.  compute.externalExts says
     * whether the set is whole (vkr_probe_compute); a listed
     * dedicated_allocation without get_memory_requirements2 leaves it false
     * (the backend would call the missing entry point). */
    VkPhysicalDeviceSubgroupSizeControlFeatures qSubgroup = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES};
    VkPhysicalDeviceSynchronization2Features qSync2 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES};
    VkPhysicalDeviceCoherentMemoryFeaturesAMD qCoherent = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD};
    bool extSubgroup = false, extSync2 = false, extCoherent = false;
    VkBool32 extFloat16 = VK_FALSE, extInt16 = VK_FALSE, extNonUniform = VK_FALSE,
             extDescIndexing = VK_FALSE;
    g_vkr.externalExts = false;
#ifdef ICO_FFX
    if (core12 && vkr_has_props2(g_vkr.phys)) {
        static const char *const ffxExts[] = {
            VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME,       /* 0 */
            VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME,     /* 1 */
            VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME,         /* 2 */
            VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME,       /* 3 */
            VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME,      /* 4 */
            VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME, /* 5 */
            VK_AMD_BUFFER_MARKER_EXTENSION_NAME,             /* 6 */
            VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME,    /* 7 */
        };

        enum { FFX_EXTS = (int)(sizeof(ffxExts) / sizeof(ffxExts[0])) };

        bool listed[FFX_EXTS] = {false};
        uint32_t n = 0;
        vkEnumerateDeviceExtensionProperties(g_vkr.phys, NULL, &n, NULL);
        VkExtensionProperties *props = calloc(n ? n : 1, sizeof(*props));
        if (props &&
            vkEnumerateDeviceExtensionProperties(g_vkr.phys, NULL, &n, props) == VK_SUCCESS) {
            for (uint32_t i = 0; i < n; i++) {
                for (int k = 0; k < FFX_EXTS; k++) {
                    listed[k] = listed[k] || strcmp(props[i].extensionName, ffxExts[k]) == 0;
                }
            }
        }
        free(props);
        /* an extension the RHI enabled already for itself is not named twice */
        for (int k = 0; k < FFX_EXTS; k++) {
            for (uint32_t i = 0; i < extCount && listed[k]; i++) {
                if (strcmp(exts[i], ffxExts[k]) == 0) {
                    listed[k] = false;
                }
            }
        }
        VkPhysicalDeviceVulkan12Features q12 = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        void *chain = &q12;
        if (listed[1]) {
            qSubgroup.pNext = chain;
            chain = &qSubgroup;
        }
        if (listed[2]) {
            qSync2.pNext = chain;
            chain = &qSync2;
        }
        if (listed[7]) {
            qCoherent.pNext = chain;
            chain = &qCoherent;
        }
        VkPhysicalDeviceFeatures2 q = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                       .pNext = chain};
        vkr_features2(g_vkr.phys, &q);
        /* VK_EXT_descriptor_indexing enabled with VkPhysicalDeviceVulkan12Features
         * chained needs its descriptorIndexing set (VUID-VkDeviceCreateInfo-
         * ppEnabledExtensionNames-02833): a device listing the extension
         * without the aggregate feature does not get the extension (its
         * non-uniform indexing feature stays, it is core 1.2) */
        const bool descIndexingDropped = listed[3] && !q12.descriptorIndexing;
        extNonUniform = listed[3] ? q12.shaderStorageBufferArrayNonUniformIndexing : VK_FALSE;
        if (descIndexingDropped) {
            listed[3] = false;
        }
        extDescIndexing = listed[3] ? VK_TRUE : VK_FALSE;
        const bool dedicatedAlone = listed[4] && !listed[5];
        char said[256] = "";
        size_t used = 0;
        for (int k = 0; k < FFX_EXTS && extCount < 48u; k++) {
            if (!listed[k] || (k == 4 && dedicatedAlone)) {
                continue;
            }
            exts[extCount++] = ffxExts[k];
            const int w = snprintf(said + used, sizeof(said) - used, "%s%s", used ? ", " : "",
                                   ffxExts[k] + 3); /* without "VK_" */
            used += w > 0 && (size_t)w < sizeof(said) - used ? (size_t)w : 0u;
        }
        extFloat16 = listed[0] ? q12.shaderFloat16 : VK_FALSE;
        /* the backend reads shaderFloat16 from the physical device, not from
         * what was enabled, and then builds its 16-bit permutations, whose
         * SPIR-V declares Int16 as well (VkPhysicalDeviceFeatures::shaderInt16,
         * else vkCreateShaderModule is a validation error): a driver
         * reporting shaderFloat16 without shaderInt16 cannot run them */
        extInt16 = extFloat16 ? avail.shaderInt16 : VK_FALSE;
        const bool float16NoInt16 = extFloat16 && !extInt16;
        extSubgroup = listed[1] && qSubgroup.subgroupSizeControl;
        extSync2 = listed[2] && qSync2.synchronization2;
        extCoherent = listed[7] && qCoherent.deviceCoherentMemory;
        g_vkr.externalExts = !dedicatedAlone && !float16NoInt16;
        VKR_LOG("external compute extensions: %s%s (features: float16 %s, int16 %s, subgroup "
                "size control %s, synchronization2 %s, storage buffer non-uniform indexing %s, "
                "descriptor indexing %s, AMD coherent memory %s)%s%s%s",
                used ? "enabled " : "none listed beyond the RHI's own", said,
                extFloat16 ? "on" : "off", extInt16 ? "on" : "off", extSubgroup ? "on" : "off",
                extSync2 ? "on" : "off", extNonUniform ? "on" : "off",
                extDescIndexing ? "on" : "off", extCoherent ? "on" : "off",
                dedicatedAlone ? "; dedicated_allocation is listed without "
                                 "get_memory_requirements2: left off, FSR 3.1 not offered"
                               : "",
                descIndexingDropped ? "; descriptor_indexing is listed without the "
                                      "descriptorIndexing feature: left off"
                                    : "",
                float16NoInt16 ? "; shaderFloat16 is offered without shaderInt16, which the "
                                 "upscaler's 16-bit shaders declare: FSR 3.1 not offered"
                               : "");
    }
#endif
    /* each feature structure carries only the one feature asked */
    memset(&qSubgroup, 0, sizeof(qSubgroup));
    qSubgroup.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES;
    qSubgroup.subgroupSizeControl = VK_TRUE;
    memset(&qSync2, 0, sizeof(qSync2));
    qSync2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES;
    qSync2.synchronization2 = VK_TRUE;
    memset(&qCoherent, 0, sizeof(qCoherent));
    qCoherent.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD;
    qCoherent.deviceCoherentMemory = VK_TRUE;

    /* the head of the feature chain (dynamicRendering); on the VkRenderPass
     * path (legacyPasses) the chain starts at what dyn points to instead
     * (featHead below): the feature is neither offered nor enabled there */
    VkPhysicalDeviceDynamicRenderingFeatures dyn = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
        .dynamicRendering = VK_TRUE,
    };
    if (g_vkr.deviceFault) {
        qFault.pNext = dyn.pNext;
        dyn.pNext = &qFault;
    }
    if (g_vkr.robust2) {
        qRobust2.pNext = dyn.pNext;
        dyn.pNext = &qRobust2;
    }
    if (g_vkr.pipeRobust) {
        qPipeRob.pNext = dyn.pNext;
        dyn.pNext = &qPipeRob;
    }
    if (g_vkr.addressReport) {
        qBind.pNext = dyn.pNext;
        dyn.pNext = &qBind;
    }
    if (g_vkr.presentWait) {
        qPw.pNext = dyn.pNext;
        qPid.pNext = &qPw;
        dyn.pNext = &qPid;
    }
    if (g_vkr.fifoLatestReady) {
        qLatest.pNext = dyn.pNext;
        dyn.pNext = &qLatest;
    }
    if (g_vkr.interlock) {
        qInterlock.pNext = dyn.pNext;
        dyn.pNext = &qInterlock;
    }
    if (g_vkr.rasterOrder) {
        qOrder.pNext = dyn.pNext;
        dyn.pNext = &qOrder;
    }
    if (g_vkr.localRead) {
        qLocal.pNext = dyn.pNext;
        dyn.pNext = &qLocal;
    }
    if (g_vkr.dynDepth && edsExt) {
        qEds.pNext = dyn.pNext;
        dyn.pNext = &qEds;
    }
    if (g_vkr.dynBlend) {
        qEds3.pNext = dyn.pNext;
        dyn.pNext = &qEds3;
    }
    if (extSubgroup) {
        qSubgroup.pNext = dyn.pNext;
        dyn.pNext = &qSubgroup;
    }
    if (extSync2) {
        qSync2.pNext = dyn.pNext;
        dyn.pNext = &qSync2;
    }
    if (extCoherent) {
        qCoherent.pNext = dyn.pNext;
        dyn.pNext = &qCoherent;
    }
    /* the submission sync (vk_sync.c): the timeline semaphore, through
     * VkPhysicalDeviceVulkan12Features at 1.2 and later, the extension's
     * own features below 1.2 (VK_KHR_timeline_semaphore enabled); nothing
     * for the fence ring, on a device without timeline semaphores (a 1.1
     * driver without the extension; ICO_VK_FAKE_API=1.1) */
    g_vkr.syncKind = !g_vkr.fakeNoTimeline && vkr_device_timeline(g_vkr.phys, g_vkr.apiVersion)
                         ? VKR_SYNC_TIMELINE
                         : VKR_SYNC_FENCES;
    if (g_vkr.syncKind == VKR_SYNC_TIMELINE && !core12) {
        exts[extCount++] = VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME;
    }
    void *featHead = g_vkr.legacyPasses ? dyn.pNext : (void *)&dyn;
    /* Vulkan12Features: the timeline semaphore, and external compute's
     * float16, non-uniform indexing and descriptorIndexing (above; the last
     * is required whenever VK_EXT_descriptor_indexing is enabled and this
     * structure is chained) */
    VkPhysicalDeviceVulkan12Features f12 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .pNext = featHead,
        .timelineSemaphore = g_vkr.syncKind == VKR_SYNC_TIMELINE ? VK_TRUE : VK_FALSE,
        .shaderFloat16 = extFloat16,
        .shaderStorageBufferArrayNonUniformIndexing = extNonUniform,
        .descriptorIndexing = extDescIndexing,
    };
    VkPhysicalDeviceTimelineSemaphoreFeaturesKHR fTimeline = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES_KHR,
        .pNext = featHead,
        .timelineSemaphore = VK_TRUE,
    };
    void *syncFeatures = featHead;
    if (g_vkr.syncKind == VKR_SYNC_TIMELINE) {
        syncFeatures = g_vkr.apiVersion >= VK_API_VERSION_1_2 ? (void *)&f12 : (void *)&fTimeline;
    } else if (extFloat16 || extNonUniform || extDescIndexing) {
        syncFeatures = &f12; /* 1.2 (the external set's condition), no timeline */
    }
    VkPhysicalDeviceFeatures2 f2 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext = syncFeatures,
        .features =
            {
                .dualSrcBlend = g_vkr.dualSrcBlend ? VK_TRUE : VK_FALSE,
                .depthBounds = g_vkr.depthBounds ? VK_TRUE : VK_FALSE,
                .samplerAnisotropy = g_vkr.anisotropy ? VK_TRUE : VK_FALSE,
                .occlusionQueryPrecise = g_vkr.occPrecise ? VK_TRUE : VK_FALSE,
                .textureCompressionBC = g_vkr.bc ? VK_TRUE : VK_FALSE,
                .sampleRateShading = g_vkr.sampleRate ? VK_TRUE : VK_FALSE,
                /* a fragment shader storing to an image (the interlock's
                 * destination read) */
                .fragmentStoresAndAtomics = g_vkr.interlock ? VK_TRUE : VK_FALSE,
                /* a vertex shader storing to a buffer (the VU record's
                 * stores, RhiLimits.vertexStores) */
                .vertexPipelineStoresAndAtomics = g_vkr.vertexStores ? VK_TRUE : VK_FALSE,
                /* gpu_robust (on by default on Android): out-of-range
                 * buffer reads give zero and writes are dropped instead of
                 * reaching other memory */
                .robustBufferAccess = g_vkr.robust ? VK_TRUE : VK_FALSE,
                /* external compute (rhi_native.h): typed loads and stores
                 * of storage images without a declared format, enabled
                 * where offered (they change nothing for the RHI's own
                 * pipelines) */
                .shaderStorageImageReadWithoutFormat = avail.shaderStorageImageReadWithoutFormat,
                .shaderStorageImageWriteWithoutFormat = avail.shaderStorageImageWriteWithoutFormat,
                /* with shaderFloat16 (above): the upscaler's 16-bit shader
                 * permutations declare the Int16 capability */
                .shaderInt16 = extInt16,
            },
    };
#ifdef ICO_RHI_MOLTENVK
    VkPhysicalDevicePortabilitySubsetFeaturesKHR subset = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR,
    };
    if (portability) {
        VkPhysicalDeviceFeatures2 query = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
            .pNext = &subset,
        };
        vkr_features2(g_vkr.phys, &query);
        subset.pNext = syncFeatures;
        f2.pNext = &subset;
    }
#endif
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = g_vkr.queueFamily,
        .queueCount = 1,
        .pQueuePriorities = &prio,
    };
    VkDeviceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &f2,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &qci,
        .enabledExtensionCount = extCount,
        .ppEnabledExtensionNames = exts,
    };
    /* a Vulkan 1.0 device without the extended queries (vkr_has_props2)
     * takes no VkPhysicalDeviceFeatures2: the core features through
     * pEnabledFeatures, and the rest of the chain (each structure there was
     * queried off, so nothing is chained) */
    if (!vkr_has_props2(g_vkr.phys)) {
        ci.pNext = f2.pNext;
        ci.pEnabledFeatures = &f2.features;
    }
    if (!VKR_CHECK(vkCreateDevice(g_vkr.phys, &ci, NULL, &g_vkr.device))) {
        return false;
    }
#ifndef ICO_RHI_MOLTENVK
    volkLoadDevice(g_vkr.device);
    if (g_vkr.fakeApi != NULL && strcmp(g_vkr.fakeApi, "1.0") == 0) {
        vkr_fake_10_entry_points(true);
    }
#endif
    vkGetDeviceQueue(g_vkr.device, g_vkr.queueFamily, 0, &g_vkr.queue);
    vkr_probe_compute(avail);
    vkr_compute_stores();
    if (g_vkr.presentWait) {
        g_vkr.waitForPresent =
            (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(g_vkr.device, "vkWaitForPresentKHR");
        if (!g_vkr.waitForPresent) {
            VKR_LOG("display timing (present wait): off, vkWaitForPresentKHR not found");
            g_vkr.presentWait = false;
        }
    }
    if (g_vkr.presentWaitFake) {
        g_vkr.presentWait = true; /* the extensions stay off (vkr_present_wait_fake) */
    }
    vkr_glass_device_made(g_vkr.device);
    /* the dynamic state's commands (through the device, as the loss
     * diagnostics' below): the core names on a 1.3 device, the EXT ones
     * otherwise; a group whose commands are not all found stays static */
    if (g_vkr.dynDepth) {
        g_vkr.cmdSetDepthTestEnable = (PFN_vkCmdSetDepthTestEnable)vkGetDeviceProcAddr(
            g_vkr.device, core13 ? "vkCmdSetDepthTestEnable" : "vkCmdSetDepthTestEnableEXT");
        g_vkr.cmdSetDepthWriteEnable = (PFN_vkCmdSetDepthWriteEnable)vkGetDeviceProcAddr(
            g_vkr.device, core13 ? "vkCmdSetDepthWriteEnable" : "vkCmdSetDepthWriteEnableEXT");
        g_vkr.cmdSetDepthCompareOp = (PFN_vkCmdSetDepthCompareOp)vkGetDeviceProcAddr(
            g_vkr.device, core13 ? "vkCmdSetDepthCompareOp" : "vkCmdSetDepthCompareOpEXT");
        if (!g_vkr.cmdSetDepthTestEnable || !g_vkr.cmdSetDepthWriteEnable ||
            !g_vkr.cmdSetDepthCompareOp) {
            VKR_LOG("dynamic state: the depth commands were not found: depth static");
            g_vkr.dynDepth = false;
        }
    }
    if (g_vkr.dynBlend) {
        g_vkr.cmdSetColorBlendEnable = (PFN_vkCmdSetColorBlendEnableEXT)vkGetDeviceProcAddr(
            g_vkr.device, "vkCmdSetColorBlendEnableEXT");
        g_vkr.cmdSetColorBlendEquation = (PFN_vkCmdSetColorBlendEquationEXT)vkGetDeviceProcAddr(
            g_vkr.device, "vkCmdSetColorBlendEquationEXT");
        g_vkr.cmdSetColorWriteMask = (PFN_vkCmdSetColorWriteMaskEXT)vkGetDeviceProcAddr(
            g_vkr.device, "vkCmdSetColorWriteMaskEXT");
        if (!g_vkr.cmdSetColorBlendEnable || !g_vkr.cmdSetColorBlendEquation ||
            !g_vkr.cmdSetColorWriteMask) {
            VKR_LOG("dynamic state: the blend commands were not found: blend static");
            g_vkr.dynBlend = false;
        }
    }
    /* the loss diagnostics' entry points (through the device, so a build
     * linked straight to its driver needs none of them) */
    if (g_vkr.deviceFault) {
        g_vkr.getFaultInfo = (PFN_vkGetDeviceFaultInfoEXT)vkGetDeviceProcAddr(
            g_vkr.device, "vkGetDeviceFaultInfoEXT");
    }
    if (g_vkr.checkpoints) {
        g_vkr.cmdSetCheckpoint =
            (PFN_vkCmdSetCheckpointNV)vkGetDeviceProcAddr(g_vkr.device, "vkCmdSetCheckpointNV");
        g_vkr.getCheckpointData = (PFN_vkGetQueueCheckpointDataNV)vkGetDeviceProcAddr(
            g_vkr.device, "vkGetQueueCheckpointDataNV");
        g_vkr.checkpoints = g_vkr.cmdSetCheckpoint && g_vkr.getCheckpointData;
    }
    if (g_vkr.addressReport) {
        VkDebugUtilsMessengerCreateInfoEXT mci = {
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
            .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
            .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT,
            .pfnUserCallback = vkr_bind_callback,
        };
        if (!VKR_CHECK(
                vkCreateDebugUtilsMessengerEXT(g_vkr.instance, &mci, NULL, &g_vkr.bindMessenger))) {
            g_vkr.bindMessenger = VK_NULL_HANDLE;
        }
    }
    {
        /* GPU timestamps when the queue writes them */
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(g_vkr.phys, &qn, NULL);
        VkQueueFamilyProperties *qp = calloc(qn ? qn : 1, sizeof(*qp));
        uint32_t bits = 0;
        if (qp) {
            vkGetPhysicalDeviceQueueFamilyProperties(g_vkr.phys, &qn, qp);
            if (g_vkr.queueFamily < qn) {
                bits = qp[g_vkr.queueFamily].timestampValidBits;
            }
            free(qp);
        }
        g_vkr.timestamps = bits > 0 && g_vkr.props.limits.timestampPeriod > 0.0f;
        g_vkr.timestampPeriod = g_vkr.props.limits.timestampPeriod;
        g_vkr.timestampMask = bits >= 64 ? ~0ull : ((1ull << bits) - 1ull);
        vkr_tsclock_init(bits); /* its line, and the calibrated clocks' entry point */
    }
    vkr_offer_line(prio); /* issue 123: the priorities and time domains on offer */
    vkr_budget_line();    /* VK_EXT_memory_budget's, or why there is none */
    /* the VkRenderPass path (legacyPasses) records vkCmdBeginRenderPass and
     * leaves these NULL (vk_renderpass.c) */
    g_vkr.cmdBeginRendering = NULL;
    g_vkr.cmdEndRendering = NULL;
    if (g_vkr.legacyPasses) {
        /* a 1.3 device on the driver row too: vkCmdBeginRendering is never
         * called there */
    } else if (core13) {
        g_vkr.cmdBeginRendering = vkCmdBeginRendering;
        g_vkr.cmdEndRendering = vkCmdEndRendering;
    } else if (!g_vkr.legacyPasses) {
        g_vkr.cmdBeginRendering = vkCmdBeginRenderingKHR;
        g_vkr.cmdEndRendering = vkCmdEndRenderingKHR;
    }

    if (!vkr_sync_init()) {
        return false;
    }
    vkr_progress_reset();

    VkCommandPoolCreateInfo pci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags =
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = g_vkr.queueFamily,
    };
    return VKR_CHECK(vkCreateCommandPool(g_vkr.device, &pci, NULL, &g_vkr.oneShotPool));
}

/* The devices whose VU fallback takes the program entries' plain variants
 * (port/shaders/vu_common.hlsli, ICO_VU_PLAIN; docs/port/RENDER.md, "The
 * fallback entries"), whose start-up set is made under the careful policy,
 * and which draw without the VU vertex pre-pass: the device table's
 * adreno-740-qualcomm row (port/rhi/rhi_device_table.c, where the evidence
 * of each setting is written: the Adreno 740, device 0x43050A01, on
 * Qualcomm's own driver by its id; Mesa's Turnip on the same GPU is another
 * compiler), read at the pick (vk_device_table.c).
 *   The plain set (VU_FALLBACK_PLAIN): the record path's modules are the
 *   same on every device; a draw it cannot take (past the record, a stage
 *   pipeline that could not be made, a failed self-test) draws through
 *   vu_X_plain_vs there instead of vu_X_vs (port/render/rd_pipeline.c
 *   rd__vu_policy_init, g_rd.vsFallback); its reason goes to
 *   RhiLimits.vuFallbackPlain.  ICO_RD_VU_EXTENDED=1 gives the fallback the
 *   extended variants anyway (the renderer reads it).
 *   The careful set (CAREFUL_PIPELINES): its reason for
 *   RhiLimits.carefulPipelines (docs/port/PIPELINES.md, "The start-up set"):
 *   the window passes rd_pipeline_policy_careful() to rd_set_pipeline_policy
 *   (batches of 8 on one thread, the pipeline cache written after each, the
 *   set stopped and the rest made on first use once the process grew past
 *   the budget or a batch took over 10 s).
 *   The pre-pass off (VU_PREPASS_OFF): its reason for RhiLimits.vuPrepassOff
 *   (the renderer's rd__vu_prepass_init logs "off by the device table
 *   (<reason>)" and [dev] vu_prepass = true written in config.toml, exported
 *   as ICO_RD_VU_PREPASS=on, draws with it anyway).  ICO_VK_FAKE_NO_PREPASS=1
 *   gives any device the reason "ICO_VK_FAKE_NO_PREPASS" where no row sets
 *   it (the ctests).
 *   The compute record off (COMPUTE_RECORD_OFF): the devices whose VU record
 *   is never written by compute dispatches (its reason for
 *   RhiLimits.computeStoresOff; the renderer then takes the render targets
 *   where the vertex shaders cannot store, rd_vu_record.c).  The hook for a
 *   driver whose compute builds fail or hang; no row sets it (v0.11.2: the
 *   Mali-G52 of issue 179 is the reason the compute record exists, and its
 *   start-up self-test falls back to the targets on a wrong picture by
 *   itself). */
static void vkr_vu_plain_only(void)
{
    const RhiDeviceVuRows rows = rhi_device_vu_rows(g_vkr.devTable);
    g_vkr.vuFallbackPlain[0] = '\0';
    g_vkr.carefulPipelines[0] = '\0';
    g_vkr.noVuPrepass[0] = '\0';
    if (rows.plain != NULL) {
        snprintf(g_vkr.vuFallbackPlain, sizeof g_vkr.vuFallbackPlain, "%s", rows.plain);
    }
    if (rows.careful != NULL) {
        snprintf(g_vkr.carefulPipelines, sizeof g_vkr.carefulPipelines, "%s", rows.careful);
    }
    if (rows.noPrepass != NULL) {
        snprintf(g_vkr.noVuPrepass, sizeof g_vkr.noVuPrepass, "%s", rows.noPrepass);
    }
    if (rows.noComputeRecord != NULL && g_vkr.computeStores) {
        g_vkr.computeStores = false;
        snprintf(g_vkr.computeStoresOff, sizeof g_vkr.computeStoresOff, "the device table: %s",
                 rows.noComputeRecord);
        VKR_LOG("compute record stores: not offered (%s)", g_vkr.computeStoresOff);
    }
}

static void vkr_fill_limits(void)
{
    const VkPhysicalDeviceLimits *l = &g_vkr.props.limits;
    RhiLimits *o = &g_vkr.limits;
    uint32_t align = (uint32_t)l->minUniformBufferOffsetAlignment;
    if ((uint32_t)l->minStorageBufferOffsetAlignment > align) {
        align = (uint32_t)l->minStorageBufferOffsetAlignment;
    }
    o->uniformAlign = align < 16u ? 16u : align;
    o->maxTextureSize = l->maxImageDimension2D;
    {
        uint32_t rt = l->maxImageDimension2D;
        const uint32_t lims[4] = {l->maxFramebufferWidth, l->maxFramebufferHeight,
                                  l->maxViewportDimensions[0], l->maxViewportDimensions[1]};
        for (int i = 0; i < 4; i++) {
            rt = lims[i] < rt ? lims[i] : rt;
        }
        o->maxRenderTargetSize = rt;
    }
    o->dualSourceBlend = g_vkr.dualSrcBlend; /* optional */
    o->stencilWrap = true;                   /* core Vulkan */
    o->depthBounds = g_vkr.depthBounds;      /* optional */
    o->depth32Attachment = g_vkr.d32fAttachment;
    /* a D24 depth copies out as packed 24-bit words, not floats */
    o->depthReadback = g_vkr.dsFormat == VK_FORMAT_D32_SFLOAT_S8_UINT;
    o->depthStencilFormatName = g_vkr.dsFormat == VK_FORMAT_D24_UNORM_S8_UINT ? "D24S8" : "D32S8";
    o->depthSampled = g_vkr.dsSampled;
    /* the device table's TILER (rows tile-vendors: Qualcomm, Arm,
     * Imagination, Samsung, Apple and Broadcom; android: every Android GPU,
     * whatever its vendor id, so a phone GPU missing from the list does not
     * take the desktop defaults) */
    o->tiler = g_vkr.devTable->value[RHI_DC_TILER] != 0;
    o->copyRowPitchAlign = 1; /* bufferRowLength is in texels; the pitch is width * texel size */
    o->copyOffsetAlign = 4;   /* bufferOffset: texel size, and 4 for depth/stencil */
    /* images carry mipLevels, views and barriers span every level, and
     * vkCmdCopyBufferToImage takes the level (vk_resource.c, vk_cmd.c) */
    o->textureMips = true;
    o->maxAnisotropy = g_vkr.anisotropy ? l->maxSamplerAnisotropy : 1.0f;
    /* dynamic uniform buffers (rhi_cmd_set_bind_group_offsets) */
    o->maxDynamicUniforms = l->maxDescriptorSetUniformBuffersDynamic;
    o->maxStorageRange = l->maxStorageBufferRange;
    /* indexed draws (VkPhysicalDeviceFeatures::fullDrawIndexUint32: the
     * limit is 2^32 - 1 when the device has the feature, at least 2^24 - 1
     * without it); logged on the device line */
    o->maxDrawIndexedIndexValue = l->maxDrawIndexedIndexValue;
    o->fullDrawIndexUint32 = g_vkr.fullDrawIndex;
    /* colour targets' bytes a pixel together: no bound in Vulkan; under
     * MoltenVK the Apple GPU's Metal family's (rhi_metal_color_bytes: 32
     * on the A9 and A10, which the VU vertex pre-pass's record does not
     * fit) */
    o->colorBytesPerPixel = g_vkr.moltenvk ? rhi_metal_color_bytes(g_vkr.props.deviceName) : 0u;
    /* the summary line's (s_driverText starts "; ") */
    o->driverText = s_driverText[0] == ';' ? s_driverText + 2 : NULL;
    o->driverName = g_vkr.driverName[0] ? g_vkr.driverName : NULL;
    o->driverVersion = g_vkr.driverVersion[0] ? g_vkr.driverVersion : NULL;
    o->driverId = g_vkr.driverID;
    o->apiMajor = VK_API_VERSION_MAJOR(g_vkr.apiVersion);
    o->apiMinor = VK_API_VERSION_MINOR(g_vkr.apiVersion);
    o->mesa = g_vkr.mesa;
    o->robustText = s_robustText[0] ? s_robustText : NULL;
    o->uniformRobustOff = g_vkr.pipeRobust;
    o->occlusionPrecise = g_vkr.occPrecise;
    o->robustDefaultOff = s_robustDefaultOff;
    /* texture packs: the BC formats (vkr_create_device enabled the feature) */
    o->bcTextures = g_vkr.bc;
    /* multisampling (vkr_msaa_counts, at device creation) */
    o->msaaCounts = g_vkr.msaaCounts | 1u;
    o->sampleRateShading = g_vkr.sampleRate;
    /* the in-pass resolve (rhi.h RhiColorAttachment.resolve): dynamic
     * rendering's resolve attachments, 4 samples */
    o->resolveInPass = !g_vkr.legacyPasses && (g_vkr.msaaCounts & 4u) != 0u;
    o->standardSampleLocations = g_vkr.props.limits.standardSampleLocations == VK_TRUE;
    /* a read-only depth sampled by its own pass (rhi.h): where its store
     * op is NONE (vk_cmd.c rhi_cmd_begin_render_pass, the same test) */
    o->depthSampledReadOnly =
        g_vkr.legacyPasses ? g_vkr.storeOpNone : g_vkr.apiVersion >= VK_API_VERSION_1_3;
    /* its stencil left untouched (rhi.h RhiDepthAttachment.stencilUntouched) */
    o->loadOpNone = o->depthSampledReadOnly && g_vkr.loadOpNone;
    o->stencilAttachRo = o->depthSampledReadOnly && g_vkr.stencilAttachRo;
    /* the destination read (vkr_create_device) */
    o->fragmentInterlock = g_vkr.interlock;
    o->rov = false;
    o->rasterOrderAttachment = g_vkr.rasterOrder;
    o->rasterOrderOff = g_vkr.rasterOrderOff[0] ? g_vkr.rasterOrderOff : NULL;
    /* the vertex shaders' stores (vkr_create_device) */
    o->vertexStores = g_vkr.vertexStores;

    o->validationLayer = g_vkr.validationOn;
    o->moltenvk = g_vkr.moltenvk;
    /* the tile-based phones' rule (vkr_tile_rule_apply): the renderer's
     * upload order follows the scopes, the summary names both */
    o->wideBarriers = g_vkr.tile.wide;
    o->polledWait = g_vkr.tile.polled;
    o->barrierWords = g_vkr.tile.wideTag;
    o->waitWords = g_vkr.tile.polledTag;
    o->tilePhone = g_vkr.tile.phone;
    /* the VU record's store passes begin on a colour target only on the
     * Intel driver row (rhi_pass_row.h: the crash inside Intel's
     * vkCmdBeginRendering) and with the subpass read on; elsewhere without
     * an attachment, as v0.11.2 (port/render/rd_vu_rec_sink.h) */
    o->storePassTarget = g_vkr.passRowHit || g_vkr.subpassRead;
    /* Qualcomm's row (rhi_pass_row.h, issue 123): its reason while it holds
       the device's passes on VkRenderPass objects */
    o->passObjectsRow = g_vkr.passRowQcom && g_vkr.legacyPasses ? g_vkr.legacyWhy : NULL;
    o->vuPrepassLoss = g_vkr.tile.noPrepass ? g_vkr.tile.prepassWhy : NULL;
    /* v0.7.10: the device profile's facts (rhi.h) */
    /* either path's read (RhiLimits.localReadSubpass: the subpass read,
     * the colour of a pass with a depth target only) */
    o->localRead = VKR_PASS_READ;
    o->localReadSubpass = g_vkr.subpassRead && !g_vkr.localRead;
    /* its decision (vkr_subpass_read_decide, rhi.h) */
    o->subpassRoute = g_vkr.subpassRoute;
    o->subpassProbe = g_vkr.subpassProbe && o->localReadSubpass;
    o->subpassOffDefault = g_vkr.subpassOffDefault;
    o->subpassWhy = g_vkr.subpassWhy[0] ? g_vkr.subpassWhy : NULL;
    o->subpassVerdictFile = g_vkr.subpassFile[0] ? g_vkr.subpassFile : NULL;
    o->subpassVerdictKey = g_vkr.subpassKey[0] ? g_vkr.subpassKey : NULL;
    o->vendorId = g_vkr.props.vendorID;
    o->dynamicDepth = g_vkr.dynDepth;
    o->dynamicBlend = g_vkr.dynBlend;
    o->uintView = true; /* mutable-format images, core in 1.2 (vk_resource.c) */
    /* the stencil aspect's own view of every sampled depth-stencil image
     * (vk_resource.c), the value in red; sampling a depth-stencil format
     * is the depth's sampled-image feature */
    o->stencilView = g_vkr.dsSampled;
    o->stencilViewChannel = 0;
    o->stencilGather = o->stencilView; /* OpImageGather on the stencil aspect */
    /* the VU shader variants' device table rows (vkr_vu_plain_only) and
     * the compiler's line, for the renderer's log (rd__vu_policy_init) */
    vkr_vu_plain_only();
    o->vuFallbackPlain = g_vkr.vuFallbackPlain[0] ? g_vkr.vuFallbackPlain : NULL;
    o->carefulPipelines = g_vkr.carefulPipelines[0] ? g_vkr.carefulPipelines : NULL;
    o->vuPrepassOff = g_vkr.noVuPrepass[0] ? g_vkr.noVuPrepass : NULL;
    /* the compute stores (vkr_compute_stores; the table's column above) */
    o->computeStores = g_vkr.computeStores;
    o->computeStoresOff = g_vkr.computeStores ? NULL : g_vkr.computeStoresOff;
    o->compilerVersion = g_vkr.compilerVersion[0] ? g_vkr.compilerVersion : NULL;
    /* ICO_VK_FAKE_LIMITS=min: the limits the renderer reads at the values
     * every Vulkan device is required to meet (the specification's Required
     * Limits table), where phone GPUs sit while desktop ones and lavapipe are
     * far past them: offsets aligned to 256 (minUniformBufferOffsetAlignment
     * and minStorageBufferOffsetAlignment are at most 256), storage ranges of
     * 2^27 bytes, 4096-texel images, 8 dynamic uniform buffers, 16x
     * anisotropy.  Each is only ever lowered, so the device stays valid for
     * what the renderer then does (tests: rd_pixel_minlimits,
     * rd_present_minlimits).  The descriptor layouts themselves are fixed
     * and inside the minimums (rd_replay.c: three sets, at most four uniform
     * buffers and one storage buffer a stage, two sampled images and a
     * sampler, four dynamic uniform buffers, no push constants). */
    if (g_vkr.fakeMinLimits) { /* read in vkr_fake_limits */
        o->uniformAlign = o->uniformAlign > 256u ? o->uniformAlign : 256u;
        o->maxTextureSize = o->maxTextureSize < 4096u ? o->maxTextureSize : 4096u;
        o->maxRenderTargetSize = o->maxRenderTargetSize < 4096u ? o->maxRenderTargetSize : 4096u;
        o->maxDynamicUniforms = o->maxDynamicUniforms < 8u ? o->maxDynamicUniforms : 8u;
        o->maxStorageRange =
            o->maxStorageRange < (1ull << 27) ? o->maxStorageRange : (uint64_t)1 << 27;
        o->maxAnisotropy = o->maxAnisotropy < 16.0f ? o->maxAnisotropy : 16.0f;
        VKR_LOG("ICO_VK_FAKE_LIMITS=min: offsets aligned to %u, storage ranges up to %llu bytes, "
                "images up to %u texels, %u dynamic uniform buffers",
                o->uniformAlign, (unsigned long long)o->maxStorageRange, o->maxTextureSize,
                o->maxDynamicUniforms);
    }
    /* RhiLimits.slotOverlap: a list of one frame slot ended, submitted and
     * presented on the submit thread while the next slot's is recorded
     * (vk_cmd.c "Frame slots").  The timeline sync only: its waits
     * (vkWaitSemaphores) need no lock against a submit, where the fence
     * path's ring is reset and rescanned by both sides.
     * ICO_VK_SLOT_OVERLAP=0 keeps the calls one at a time */
    {
        const char *e = getenv("ICO_VK_SLOT_OVERLAP");
        const bool off = e != NULL && strcmp(e, "0") == 0;
        g_vkr.slotOverlap = !off && g_vkr.syncKind == VKR_SYNC_TIMELINE;
        o->slotOverlap = g_vkr.slotOverlap;
        o->progressRead = g_vkr.syncKind == VKR_SYNC_TIMELINE; /* rhi_submitted_finished */
        VKR_LOG("frame slots: %s",
                g_vkr.slotOverlap
                    ? "apart (a picture's list may be submitted and presented on another thread "
                      "while the next one records; ICO_VK_SLOT_OVERLAP=0 keeps the calls one at a "
                      "time)"
                : off ? "one call at a time (ICO_VK_SLOT_OVERLAP=0)"
                      : "one call at a time (the fence sync: no timeline semaphore)");
    }
}

/* ------------------------------------------------------------- lifecycle */
/* rhi_set_vulkan_loader's function; outside g_vkr, which rhi_init clears */
static PFN_vkGetInstanceProcAddr s_loaderGipa;

void rhi_set_vulkan_loader(void *getInstanceProcAddr)
{
    s_loaderGipa = (PFN_vkGetInstanceProcAddr)getInstanceProcAddr;
}

/* a driver the program loaded (an Android build's driver package) */
static bool vkr_loader_custom(void)
{
    return s_loaderGipa != NULL;
}

bool rhi_init(const RhiDeviceDesc *desc)
{
    if (g_vkr.initialised) {
        return true;
    }
    memset(&g_vkr, 0, sizeof(g_vkr));
    VkResult vr;
    /* a driver the program loaded (rhi_set_vulkan_loader) first */
    PFN_vkGetInstanceProcAddr gipa = s_loaderGipa;
#ifdef ICO_RHI_HAVE_SDL
    if (!gipa && desc->sdlWindow) {
        /* SDL loaded the Vulkan loader for the window (SDL_WINDOW_VULKAN);
         * share it so both see the same instance functions */
        gipa = (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
        if (!gipa) {
            VKR_LOG("SDL_Vulkan_GetVkGetInstanceProcAddr: %s", SDL_GetError());
            return false;
        }
    }
#endif
#ifdef ICO_RHI_MOLTENVK
    /* SDL's surface and the backend must use the same statically linked driver. */
    if (gipa && gipa != vkGetInstanceProcAddr) {
        VKR_LOG("the Vulkan loader differs from the linked MoltenVK driver");
        return false;
    }
    vr = VK_SUCCESS;
#else
    if (gipa) {
        volkInitializeCustom(gipa);
        vr = VK_SUCCESS;
    } else {
        vr = volkInitialize();
    }
#endif
    if (vr != VK_SUCCESS) {
        VKR_LOG("no Vulkan loader (libvulkan / vulkan-1.dll) found");
        rhi_start_note("vulkan", "no Vulkan driver was found");
        return false;
    }
    vkr_scan_injectors(); /* rhi_injector_name */
    if (!vkr_create_instance(desc)) {
        rhi_shutdown();
        return false;
    }
    if (desc->sdlWindow) {
#ifdef ICO_RHI_HAVE_SDL
        g_vkr.window = desc->sdlWindow;
#ifdef __ANDROID__
        /* SDL's surface call goes through its own loader, which is
           not the one a driver the program loaded answers to */
        if (!vkr_create_window_surface(desc->sdlWindow, &g_vkr.surface)) {
            VKR_LOG("no surface on the window (no native window yet, or the call failed)");
            rhi_shutdown();
            return false;
        }
#else
        if (!SDL_Vulkan_CreateSurface((SDL_Window *)desc->sdlWindow, g_vkr.instance, NULL,
                                      &g_vkr.surface)) {
            VKR_LOG("SDL_Vulkan_CreateSurface: %s", SDL_GetError());
            /* the failed-start box's and Automatic's reason (issue 253: on
               SDL's kmsdrm a window that is not one of the display's modes
               ends here; the window host opens at the display's mode there) */
            rhi_start_note("vulkan",
                           "the system could not make a Vulkan surface on the game's "
                           "window (%s)",
                           SDL_GetError());
            rhi_shutdown();
            return false;
        }
#endif
#endif
    }
    if (!vkr_pick_device() || !vkr_create_device()) {
        rhi_shutdown();
        return false;
    }
    vkr_fill_limits();
    vkr_compile_serial_init(); /* RhiLimits.serialPipelines, issue 188 */
    vkr_pipeline_cache_init();
    if (!vkr_pool_init(&g_vkr.buffers, "buffer", 4096, sizeof(VkrBuffer)) ||
        !vkr_pool_init(&g_vkr.textures, "texture", 8192, sizeof(VkrTexture)) ||
        !vkr_pool_init(&g_vkr.samplers, "sampler", 256, sizeof(VkSampler)) ||
        !vkr_pool_init(&g_vkr.shaders, "shader", 512, sizeof(VkrShader)) ||
        !vkr_pool_init(&g_vkr.layouts, "bind group layout", 64, sizeof(VkrLayout)) ||
        !vkr_pool_init(&g_vkr.pipelines, "pipeline", RHI_PIPELINE_POOL_MAX, sizeof(VkrPipeline))) {
        rhi_shutdown();
        return false;
    }
    if (!vkr_frames_init()) {
        rhi_shutdown();
        return false;
    }
    g_vkr.initialised = true;
    if (g_vkr.surface) {
        int w = 0, h = 0;
#ifdef ICO_RHI_HAVE_SDL
        SDL_GetWindowSizeInPixels((SDL_Window *)g_vkr.window, &w, &h);
#endif
        if (!vkr_swapchain_create((uint32_t)w, (uint32_t)h, desc->vsync)) {
            /* the window's first swapchain (reported for Vulkan through an
               X11 window in ChromeOS's Linux environment): the start fails,
               so Automatic goes on to OpenGL (window_host.c
               window_fallback_backend, gl_switch_rule_test's walk) */
            VKR_LOG("the window's first swapchain (%dx%d pixels) could not be made; the device "
                    "is given up",
                    w, h);
            rhi_start_note("vulkan", "the system could not give the game's window Vulkan "
                                     "pictures (its swapchain could not be made)");
            rhi_shutdown();
            return false;
        }
    }
    /* the line ends with the paths the version gave: the render passes
     * (dynamic rendering or VkRenderPass objects) and the submission sync
     * (vk_sync.c), and the ICO_VK_FAKE_API profile in force */
    VKR_LOG("%s (Vulkan %u.%u.%u%s)%s%s; index values up to %u (full 32-bit range %s); render "
            "passes %s%s%s%s; sync %s%s%s",
            g_vkr.adapterName, VK_API_VERSION_MAJOR(g_vkr.apiVersion),
            VK_API_VERSION_MINOR(g_vkr.apiVersion), VK_API_VERSION_PATCH(g_vkr.apiVersion),
            s_driverText, g_vkr.moltenvk ? "; MoltenVK" : "", g_vkr.surface ? "" : ", headless",
            g_vkr.limits.maxDrawIndexedIndexValue,
            g_vkr.limits.fullDrawIndexUint32 ? "offered" : "not offered",
            g_vkr.legacyPasses ? "legacy" : "dynamic", g_vkr.legacyWhy ? " (" : "",
            g_vkr.legacyWhy ? g_vkr.legacyWhy : "", g_vkr.legacyWhy ? ")" : "", vkr_sync_name(),
            g_vkr.fakeApi ? "; ICO_VK_FAKE_API=" : "", g_vkr.fakeApi ? g_vkr.fakeApi : "");
    return true;
}

uint32_t vkr_test_api_version(void)
{
    return g_vkr.apiVersion;
}

bool vkr_test_legacy_passes(void)
{
    return g_vkr.legacyPasses;
}

bool vkr_test_subpass_read(uint32_t *passes, uint32_t *skipped, uint32_t *misfit)
{
    if (passes) {
        *passes = g_vkr.subpassPasses;
    }
    if (skipped) {
        *skipped = g_vkr.subpassSkipped;
    }
    if (misfit) {
        *misfit = g_vkr.subpassMisfit;
    }
    return g_vkr.subpassRead;
}

bool vkr_test_view_usage(void)
{
    return g_vkr.viewUsage;
}

bool vkr_test_props2(void)
{
    return g_vkr.phys != VK_NULL_HANDLE && vkr_has_props2(g_vkr.phys);
}

void rhi_shutdown(void)
{
    vkr_subpass_probe_unmark();
    if (g_vkr.device) {
        vkDeviceWaitIdle(g_vkr.device);
        vkr_present_wait_shutdown(); /* the thread waiting on presents */
        vkr_swapchain_destroy();
        vkr_frames_shutdown();
        vkr_release_all_objects();
        if (g_vkr.oneShotPool) {
            vkDestroyCommandPool(g_vkr.device, g_vkr.oneShotPool, NULL);
        }
        vkr_sync_destroy();
        vkr_pipeline_cache_shutdown();
        vkr_glass_device_gone();
        vkDestroyDevice((VKR_D179_CRUMB_FREE(), g_vkr.device), NULL);
    }
    vkr_compile_serial_shutdown();
    vkr_pool_free(&g_vkr.buffers);
    vkr_pool_free(&g_vkr.textures);
    vkr_pool_free(&g_vkr.samplers);
    vkr_pool_free(&g_vkr.shaders);
    vkr_pool_free(&g_vkr.layouts);
    vkr_pool_free(&g_vkr.pipelines);
    if (g_vkr.instance) {
        if (g_vkr.surface) {
            vkDestroySurfaceKHR(g_vkr.instance, g_vkr.surface, NULL);
        }
        if (g_vkr.messenger) {
            vkDestroyDebugUtilsMessengerEXT(g_vkr.instance, g_vkr.messenger, NULL);
        }
        if (g_vkr.bindMessenger) {
            vkDestroyDebugUtilsMessengerEXT(g_vkr.instance, g_vkr.bindMessenger, NULL);
        }
        vkDestroyInstance(g_vkr.instance, NULL);
    }
    vkr_alloc_table_free();
    uint32_t errors = g_vkr.validationErrors;
    memset(&g_vkr, 0, sizeof(g_vkr));
    g_vkr.validationErrors = errors; /* readable after shutdown, for tests */
}

RhiBackendKind rhi_backend(void)
{
    return RHI_BACKEND_VULKAN;
}

const RhiLimits *rhi_limits(void)
{
    return &g_vkr.limits;
}

const char *rhi_adapter_name(void)
{
    return g_vkr.adapterName;
}

uint32_t rhi_adapter_list(RhiAdapterInfo *out, uint32_t max)
{
    for (uint32_t i = 0; out != NULL && i < max && i < s_adapterCount; i++) {
        out[i] = s_adapters[i];
    }
    return s_adapterCount;
}

void rhi_set_adapter_wanted(const char *name)
{
    snprintf(s_adapterWanted, sizeof(s_adapterWanted), "%s", name != NULL ? name : "");
}

bool rhi_device_lost(void)
{
    return __atomic_load_n(&g_vkr.deviceLost, __ATOMIC_ACQUIRE);
}

/* any thread (rhi.h): the values vk_cmd.c stores, no Vulkan call (the
 * device may be hung under the thread that submitted) */
bool rhi_gpu_progress(RhiGpuProgress *out)
{
    const uint64_t now = vkr_now_ns();
    memset(out, 0, sizeof(*out));
    out->submitted = __atomic_load_n(&g_vkr.progSubmitted, __ATOMIC_ACQUIRE);
    out->finished = __atomic_load_n(&g_vkr.progFinished, __ATOMIC_ACQUIRE);
    out->waitingFor = __atomic_load_n(&g_vkr.progWaitingFor, __ATOMIC_ACQUIRE);
    out->replay = __atomic_load_n(&g_vkr.progReplay, __ATOMIC_RELAXED);
    out->frame = __atomic_load_n(&g_vkr.progFrame, __ATOMIC_RELAXED);
    vkr_pipe_background_progress(&out->bgPipesDone, &out->bgPipesLeft);
    {
        /* the tags of the submission whose wait failed and of the first one
           above `finished`, from the last submissions (atomic words the
           submitting thread stores in vkr_note_submit, the slot after the
           newest first: cnt % VKR_SUBMIT_HISTORY).  That slot is the oldest
           of a full history and the one a submit in progress overwrites, so
           it is not read (the newest seven are); and when the count moved
           while they were read, a later submit may have overwritten one of
           them: read again (at most four times; the last read stands) */
        const uint64_t lostWait = __atomic_load_n(&g_vkr.lostWaitValue, __ATOMIC_RELAXED);
        for (int attempt = 0; attempt < 4; attempt++) {
            const uint32_t cnt = __atomic_load_n(&g_vkr.progTagCount, __ATOMIC_ACQUIRE);
            const uint32_t n = cnt < VKR_SUBMIT_HISTORY ? cnt : VKR_SUBMIT_HISTORY - 1u;

            out->openReplay = out->openFrame = 0;
            out->lostReplay = out->lostFrame = 0;
            for (uint32_t k = 0; k < n; k++) {
                const uint32_t i = (cnt - n + k) % VKR_SUBMIT_HISTORY;
                const uint64_t value = __atomic_load_n(&g_vkr.progTagValue[i], __ATOMIC_RELAXED);
                const uint64_t tag = __atomic_load_n(&g_vkr.progTagTag[i], __ATOMIC_RELAXED);

                if (out->openReplay == 0 && value > out->finished) {
                    out->openReplay = (uint32_t)(tag >> 32);
                    out->openFrame = (uint32_t)tag;
                }
                if (lostWait != 0 && value == lostWait) {
                    out->lostReplay = (uint32_t)(tag >> 32);
                    out->lostFrame = (uint32_t)tag;
                }
            }
            if (__atomic_load_n(&g_vkr.progTagCount, __ATOMIC_ACQUIRE) == cnt) {
                break;
            }
        }
    }
    {
        /* the recording thread's fence wait and the submit thread's wait
           before its present (rhi_wait_submitted, a pair of its own): the
           older of the two in progress, so a wait that never ends keeps one
           value while the other thread's short waits come and go (the GPU
           hang limit counts one submission's wait, gpu_hang.h) */
        uint64_t since = __atomic_load_n(&g_vkr.progWaitSinceNs, __ATOMIC_RELAXED);
        const uint64_t pre = __atomic_load_n(&g_vkr.progPresentFor, __ATOMIC_ACQUIRE);
        const uint64_t preSince = __atomic_load_n(&g_vkr.progPresentSinceNs, __ATOMIC_RELAXED);
        if (pre != 0 && (out->waitingFor == 0 || preSince < since)) {
            out->waitingFor = pre;
            since = preSince;
        }
        if (out->waitingFor != 0) {
            out->waitingNs = now > since ? now - since : 0;
        }
    }
    {
        /* the time since a finish was last seen (vkr_progress_finished's
           stamp), with a wait above it in progress: the GPU's current
           submission's time as its current one at most (issue 179: a slot
           wait with two pictures in flight spends its first part queued
           behind the picture before) */
        const uint64_t at = __atomic_load_n(&g_vkr.progFinishedNs, __ATOMIC_ACQUIRE);

        if (at != 0) {
            out->headKnown = true;
            if (out->waitingFor > out->finished) {
                out->headNs = now > at ? now - at : 0;
            }
        }
    }
    if (out->submitted != 0) {
        const uint64_t at = __atomic_load_n(&g_vkr.progSubmitNs, __ATOMIC_RELAXED);
        out->submittedAgoNs = now > at ? now - at : 0;
    }
    return true;
}

/* The device-local heaps' budget and use (VK_EXT_memory_budget), summed,
 * read again when the last read is 250 ms old (any thread: a physical
 * device query, no queue or device object; not after a loss) */
static void vkr_budget_read(uint64_t *budget, uint64_t *use)
{
    const uint64_t now = vkr_now_ns();
    const uint64_t at = __atomic_load_n(&g_vkr.budgetAtNs, __ATOMIC_ACQUIRE);
    if (!g_vkr.deviceLost && (at == 0 || now - at >= 250000000ull)) {
        VkPhysicalDeviceMemoryBudgetPropertiesEXT b = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT,
        };
        VkPhysicalDeviceMemoryProperties2 p2 = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
            .pNext = &b,
        };
        vkGetPhysicalDeviceMemoryProperties2(g_vkr.phys, &p2);
        uint64_t sb = 0, su = 0;
        const uint32_t n = p2.memoryProperties.memoryHeapCount < VK_MAX_MEMORY_HEAPS
                               ? p2.memoryProperties.memoryHeapCount
                               : VK_MAX_MEMORY_HEAPS;
        for (uint32_t i = 0; i < n; i++) {
            if (p2.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                sb += b.heapBudget[i];
                su += b.heapUsage[i];
            }
        }
        __atomic_store_n(&g_vkr.budgetBytes, sb, __ATOMIC_RELAXED);
        __atomic_store_n(&g_vkr.budgetUse, su, __ATOMIC_RELAXED);
        __atomic_store_n(&g_vkr.budgetAtNs, now ? now : 1u, __ATOMIC_RELEASE);
    }
    *budget = __atomic_load_n(&g_vkr.budgetBytes, __ATOMIC_RELAXED);
    *use = __atomic_load_n(&g_vkr.budgetUse, __ATOMIC_RELAXED);
}

/* the memory budget's line at the device's start (vkr_create_device) */
static void vkr_budget_line(void)
{
    if (!g_vkr.memBudget) {
        fprintf(stderr,
                "rhi_vk: memory budget: %s: the start-up's allocations take the record's own "
                "limit, and no video memory use is in the lines\n",
                g_vkr.tile.phone ? "not asked (a tile-based phone GPU: the device made as before; "
                                   "the system's free memory is the measure)"
                                 : "not offered (no VK_EXT_memory_budget, or a Vulkan 1.0 device)");
        return;
    }
    uint64_t budget = 0, use = 0;
    vkr_budget_read(&budget, &use);
    fprintf(stderr,
            "rhi_vk: memory budget: VK_EXT_memory_budget: the device-local heaps' budget %llu MB, "
            "%llu MB in use, %llu MB free: the start-up's allocations take at most half of what "
            "is free; the slow-replay line's video memory and the 90 %% line read it\n",
            (unsigned long long)(budget >> 20), (unsigned long long)(use >> 20),
            (unsigned long long)((budget > use ? budget - use : 0u) >> 20));
}

void rhi_get_stats(RhiStats *out)
{
    if (out) {
        *out = g_vkr.stats;
        if (g_vkr.memBudget) {
            uint64_t budget = 0, use = 0;
            vkr_budget_read(&budget, &use);
            out->videoMemBudget = budget;
            out->videoMemUsage = use;
            out->videoMemAvailable = budget > use ? budget - use : 0u;
        }
        /* what a list's end, a submit and a present added, from either
           thread (VkrState.late) */
        out->barriers += __atomic_load_n(&g_vkr.late.barriers, __ATOMIC_RELAXED);
        out->fragmentHolds += __atomic_load_n(&g_vkr.late.fragmentHolds, __ATOMIC_RELAXED);
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < 8; i++) {
                out->holdSites[k][i] = __atomic_load_n(&g_vkr.holdSite[k][i], __ATOMIC_RELAXED);
            }
        }
        out->submits += __atomic_load_n(&g_vkr.late.submits, __ATOMIC_RELAXED);
        out->presents += __atomic_load_n(&g_vkr.late.presents, __ATOMIC_RELAXED);
        out->presentNs += __atomic_load_n(&g_vkr.late.presentNs, __ATOMIC_RELAXED);
        out->acquireReadyAtSubmit = __atomic_load_n(&g_vkr.late.acquireReady, __ATOMIC_RELAXED);
        out->acquireNotReady = __atomic_load_n(&g_vkr.late.acquireNotReady, __ATOMIC_RELAXED);
        out->memoryLive = g_vkr.memLive;
        out->memoryPeak = g_vkr.memPeak;
        out->memoryLiveBytes = g_vkr.memLiveBytes;
        out->memoryPeakBytes = g_vkr.memPeakBytes;
        out->memoryLimit = g_vkr.props.limits.maxMemoryAllocationCount;
        out->pipelinePoolSize = g_vkr.pipelines.cap;
        out->pipelinesLive = g_vkr.pipelines.next - g_vkr.pipelines.freeCount;
        out->pipelinesPeak = g_vkr.pipelines.next;
        out->pipelinePoolFull = g_vkr.pipelines.full;
        out->swapImages = g_vkr.swapchain ? g_vkr.swapImageCount : 0;
        out->swapAcquired =
            g_vkr.swapchain ? __atomic_load_n(&g_vkr.swapAcquired, __ATOMIC_RELAXED) : 0;
    }
}

bool rhi_timestamps_supported(void)
{
    return g_vkr.timestamps;
}

/* every Vulkan device has occlusion queries (precise or not: rhi.h) */
bool rhi_occlusion_supported(void)
{
    return g_vkr.initialised && !g_vkr.deviceLost;
}

/* The rhi_create_backend entry (port/rhi/rhi_backend.h). */
RHI_BACKEND_DEFINE(rhi_backend_vk, "vulkan");

#if ICO_DIAG179
/* issue 179's test build: robust access on the reporter's GPU, an Arm Mali,
   decided from the chosen device's Vulkan vendor id (0x13B5, the device
   table's own test; the tests' fake vendor as the table takes it), as the
   safe base ran it there; called just before the device's robust choice
   reads ICO_GPU_ROBUST (VKR_D179_ROBUST, vk_internal.h), so the variable is
   set for that read; the window's robust step runs before the renderer and
   takes it from the last start's record (window_diag179.c), and its
   settings write is refused by the file gate either way; a part that sets
   it to 0 (the lean pre-pass part) is left so; any other GPU keeps the
   release's choice, and a [dev] gpu_robust the player wrote still rules.  At the file's end: the release's
   lines (their __LINE__s) stay where they are */
void vkr_d179_robust_pick(void)
{
    const uint32_t v = g_vkr.devFakes.vendorSet != 0 ? g_vkr.devFakes.vendor : g_vkr.props.vendorID;
    const int arm = v == 0x13B5u;
    if (arm && getenv("ICO_GPU_ROBUST") == NULL) {
        setenv("ICO_GPU_ROBUST", "1", 0);
    }
    fprintf(stderr,
            "rhi_vk: issue 179's test build: robust access %s (the device's vendor id 0x%04X)\n",
            arm ? "on (an Arm Mali)" : "as the release chooses (not an Arm Mali)", (unsigned)v);
}
#endif
