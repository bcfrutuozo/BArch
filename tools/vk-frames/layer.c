// VK_LAYER_BARCH_frames: writes down when a game hands over each frame, and nothing else, for barch-lightsd to read
// (control/src/perf, docs/performance.md). On Windows the system tells it; here nothing does, MangoHud's log being a
// line of text a frame.
//
// The times go into a ring in shared memory, /dev/shm/barch-frames-<pid>: one clock read and one store a frame, no
// lock, no system call. Everything goes through Vulkan here (DXVK and VKD3D for Direct3D), so every game is seen.
//
// Implicit layer, enabled only when BARCH_FRAMES=1 (set by the launchers in games/). Built and installed by build.sh.

#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#include <vulkan/vk_layer.h>

#include "ring.h"

#define EXPORT __attribute__((visibility("default")))

// The next layer's entry points dispatch on the handle, so one global copy of each is enough (as in vk-format-fix);
// the device's own vkQueuePresentKHR is asked for as devices come.
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static PFN_vkGetInstanceProcAddr next_gipa;
static PFN_vkGetDeviceProcAddr next_gdpa;
static _Atomic(PFN_vkQueuePresentKHR) next_present;
static _Atomic(struct barch_ring *) ring;
static pid_t owner;          // a child made by fork must not write in it

static void open_ring(void) {
    if (atomic_load(&ring) && owner == getpid()) return;
    char name[64];
    snprintf(name, sizeof name, BARCH_RING_PATH, (int)getpid());
    int fd = open(name, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return;
    struct barch_ring *r = MAP_FAILED;
    if (ftruncate(fd, sizeof *r) == 0) r = mmap(NULL, sizeof *r, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (r == MAP_FAILED) return;
    owner = getpid();
    r->magic = BARCH_RING_MAGIC;
    atomic_store(&ring, r);
}

__attribute__((destructor)) static void leave(void) {
    if (!atomic_load(&ring) || owner != getpid()) return;
    char name[64];
    snprintf(name, sizeof name, BARCH_RING_PATH, (int)getpid());
    unlink(name);
}

static VKAPI_ATTR VkResult VKAPI_CALL frames_QueuePresentKHR(VkQueue queue, const VkPresentInfoKHR *info) {
    struct barch_ring *r = atomic_load_explicit(&ring, memory_order_relaxed);
    if (r) {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);          // the vDSO: no system call
        uint64_t n = atomic_fetch_add_explicit(&r->next, 1, memory_order_relaxed);
        atomic_store_explicit(&r->ns[n % BARCH_RING_FRAMES], (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec, memory_order_release);
    }
    return atomic_load_explicit(&next_present, memory_order_relaxed)(queue, info);
}

static VKAPI_ATTR VkResult VKAPI_CALL frames_CreateInstance(const VkInstanceCreateInfo *info, const VkAllocationCallbacks *alloc, VkInstance *instance) {
    VkLayerInstanceCreateInfo *link = NULL;
    for (const VkBaseInStructure *s = info->pNext; s && !link; s = s->pNext) {
        VkLayerInstanceCreateInfo *l = (VkLayerInstanceCreateInfo *)s;
        if (s->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && l->function == VK_LAYER_LINK_INFO) link = l;
    }
    if (!link) return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkGetInstanceProcAddr gipa = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    link->u.pLayerInfo = link->u.pLayerInfo->pNext;
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
    if (!create) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r = create(info, alloc, instance);
    if (r != VK_SUCCESS) return r;
    pthread_mutex_lock(&lock);
    next_gipa = gipa;
    pthread_mutex_unlock(&lock);
    return r;
}

static VKAPI_ATTR VkResult VKAPI_CALL frames_CreateDevice(VkPhysicalDevice gpu, const VkDeviceCreateInfo *info, const VkAllocationCallbacks *alloc, VkDevice *device) {
    VkLayerDeviceCreateInfo *link = NULL;
    for (const VkBaseInStructure *s = info->pNext; s && !link; s = s->pNext) {
        VkLayerDeviceCreateInfo *l = (VkLayerDeviceCreateInfo *)s;
        if (s->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && l->function == VK_LAYER_LINK_INFO) link = l;
    }
    if (!link) return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkGetInstanceProcAddr gipa = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr gdpa = link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    link->u.pLayerInfo = link->u.pLayerInfo->pNext;
    PFN_vkCreateDevice create = (PFN_vkCreateDevice)gipa(VK_NULL_HANDLE, "vkCreateDevice");
    if (!create) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r = create(gpu, info, alloc, device);
    if (r != VK_SUCCESS) return r;
    pthread_mutex_lock(&lock);
    next_gdpa = gdpa;
    PFN_vkQueuePresentKHR present = (PFN_vkQueuePresentKHR)gdpa(*device, "vkQueuePresentKHR");
    if (present) {          // a device that shows nothing (a video decoder's) has none
        atomic_store(&next_present, present);
        open_ring();
    }
    pthread_mutex_unlock(&lock);
    return r;
}

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL frames_GetDeviceProcAddr(VkDevice device, const char *name) {
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)frames_GetDeviceProcAddr;
    PFN_vkVoidFunction f = next_gdpa ? next_gdpa(device, name) : NULL;
    return f && !strcmp(name, "vkQueuePresentKHR") ? (PFN_vkVoidFunction)frames_QueuePresentKHR : f;
}

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL frames_GetInstanceProcAddr(VkInstance instance, const char *name) {
    if (!strcmp(name, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)frames_GetInstanceProcAddr;
    if (!strcmp(name, "vkCreateInstance")) return (PFN_vkVoidFunction)frames_CreateInstance;
    if (!strcmp(name, "vkCreateDevice")) return (PFN_vkVoidFunction)frames_CreateDevice;
    if (!strcmp(name, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)frames_GetDeviceProcAddr;
    PFN_vkVoidFunction f = next_gipa ? next_gipa(instance, name) : NULL;
    // a program that asks the instance for it instead of the device
    return f && !strcmp(name, "vkQueuePresentKHR") ? (PFN_vkVoidFunction)frames_QueuePresentKHR : f;
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL frames_NegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *v) {
    if (v->loaderLayerInterfaceVersion > 2) v->loaderLayerInterfaceVersion = 2;
    v->pfnGetInstanceProcAddr = frames_GetInstanceProcAddr;
    v->pfnGetDeviceProcAddr = frames_GetDeviceProcAddr;
    v->pfnGetPhysicalDeviceProcAddr = NULL;
    return VK_SUCCESS;
}
