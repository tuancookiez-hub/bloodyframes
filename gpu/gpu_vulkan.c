// Draws with Vulkan 1.2 on cards of every brand. The loader is a part of the system and looked for at run time, so there is nothing to
// install, and the program still starts without it.
//
// Little is asked of a card: that kernels may follow addresses (bufferDeviceAddress), as with CUDA, and what every Vulkan 1.2 has.
// Their arguments are push constants, so nothing has to be described or bound but the kernel itself.
//
// A stream gathers its commands in a list, which leaves when it has grown long or when somebody waits. Between any two commands
// stands a barrier, so each sees what those before it wrote, as in a stream of CUDA.
#include "gpu.h"
#include "gpu_vulkan.h"
#include "gpu_spirv.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define LOADER "vulkan-1.dll"
typedef SRWLOCK Lock;
#define OPEN_LOCK SRWLOCK_INIT
static void lock(Lock *l) { AcquireSRWLockExclusive(l); }
static void unlock(Lock *l) { ReleaseSRWLockExclusive(l); }
#else
#include <pthread.h>
#define LOADER "libvulkan.so.1"
typedef pthread_mutex_t Lock;
#define OPEN_LOCK PTHREAD_MUTEX_INITIALIZER
static void lock(Lock *l) { pthread_mutex_lock(l); }
static void unlock(Lock *l) { pthread_mutex_unlock(l); }
#endif

// Left for other programs, or an eighth of a small heap.
#define RESERVE ((size_t)256 << 20)
// A list leaves after so many commands, or when its kernels go over so many pixels. The system takes a card that is busy with one list
// for seconds for hung, and slow ones need a while for a large frame.
#define FULL 64
#define HEAVY ((uint64_t)32 << 20)
// Nanoseconds after which a card that does not answer counts as lost.
#define PATIENCE 60000000000ull
// Items in a group along x and y, see tools/kernel.py.
#define GROUP 8
#define QUEUES 4

#define DECLARE(type, name, args) static type(VKAPI *name) args;
VULKAN_LOADER(DECLARE) VULKAN_INSTANCE(DECLARE) VULKAN_DEVICE(DECLARE)

// A piece of memory with a buffer all over it. `host` is where the program sees it, if it does.
typedef struct { Dev at; char *host; size_t n; uint32_t heap; VkBuffer buffer; VkDeviceMemory memory; } Block;
typedef struct { Block *list; uint32_t n, cap; } Blocks;
typedef struct { VkPipeline pipeline; int bad; } Kernel;
typedef struct {
    VkCommandPool pool;
    // `used` lists have left since the last wait. The next one has `length` commands so far.
    VkCommandBuffer *lists;
    uint32_t have, used, length, queue;
    uint64_t pixels;
    // Counts the lists that are through; `sent` have left.
    VkSemaphore through;
    uint64_t sent;
} Stream;

static VkPhysicalDevice card;
static VkDevice device;
static VkPipelineLayout layout;
static VkPhysicalDeviceMemoryProperties memory;
static struct { VkQueue queue; Lock lock; } queues[QUEUES] = {{0, OPEN_LOCK}, {0, OPEN_LOCK}, {0, OPEN_LOCK}, {0, OPEN_LOCK}};
static uint32_t family, nqueues, next_queue, vendor;
// Whether the card has no memory of its own, and whether the driver tells how full the memory is.
static int sharing, budgets;
// Types of memory: for sheets, in the order they are tried, for what is sent, and for what is fetched.
static uint32_t places[32], nplaces, sending, fetching;
static size_t largest;
static uint32_t most_blocks;
static size_t taken[16];
// 1 when the card is lost, 2 when it may still be at work.
static volatile int lost;

// `own` is in the order of its addresses. `books` guards the memory, and `making` the kernels.
static Blocks own, lent;
static Lock books = OPEN_LOCK, making = OPEN_LOCK;
#define KERNELS (sizeof bf_spirv / sizeof *bf_spirv)
static Kernel kernels[KERNELS];

static int failed(VkResult r) {
    if (r == VK_ERROR_DEVICE_LOST && !lost) lost = 1;
    if (r == VK_TIMEOUT) lost = 2;
    return r != VK_SUCCESS;
}

// The family of queues for kernels, better one that does not draw the screen too. Gives how many it has.
static uint32_t queues_of(VkPhysicalDevice d, uint32_t *at) {
    VkQueueFamilyProperties list[32];
    uint32_t n = 32, best = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(d, &n, list);
    for (uint32_t i = 0; i < n; i++) {
        if (!(list[i].queueFlags & VK_QUEUE_COMPUTE_BIT) || (best && list[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
        if (best && !(list[*at].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
        best = list[i].queueCount;
        *at = i;
    }
    return best;
}
static VkPhysicalDeviceMemoryProperties memory_of(VkPhysicalDevice d) {
    VkPhysicalDeviceMemoryProperties2 m = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
    vkGetPhysicalDeviceMemoryProperties2(d, &m);
    return m.memoryProperties;
}
// How good a card is: one of its own before one inside the processor, then one whose driver has passed Vulkan's tests, then the one with
// more memory. 0 when it cannot run the kernels. A driver that only pretends to be a card counts when it was asked for.
static uint64_t worth(VkPhysicalDevice d, int asked) {
    VkPhysicalDeviceDriverProperties driver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 about = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
    vkGetPhysicalDeviceProperties2(d, &about);
    const VkPhysicalDeviceProperties *p = &about.properties;
    uint32_t at;
    if (p->apiVersion < VK_API_VERSION_1_2 || !queues_of(d, &at)) return 0;
    VkPhysicalDeviceTimelineSemaphoreFeatures semaphores = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES};
    VkPhysicalDeviceBufferDeviceAddressFeatures addresses = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, &semaphores};
    VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &addresses};
    vkGetPhysicalDeviceFeatures2(d, &features);
    if (!semaphores.timelineSemaphore || !addresses.bufferDeviceAddress) return 0;
    uint64_t rank = p->deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4 : p->deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 3 : p->deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 2 : asked;
    VkPhysicalDeviceMemoryProperties m = memory_of(d);
    uint64_t size = 0, tested = driver.conformanceVersion.major > 0;
    for (uint32_t i = 0; i < m.memoryHeapCount; i++) if (m.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && m.memoryHeaps[i].size > size) size = m.memoryHeaps[i].size;
    return rank ? rank << 60 | tested << 59 | size : 0;
}

static VkBuffer buffer_of(size_t n) {
    VkBufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = n,
        .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT};
    VkBuffer buffer;
    return failed(vkCreateBuffer(device, &info, NULL, &buffer)) ? NULL : buffer;
}
// Chooses the types of memory among those that buffers can lie in.
static int choose_memory(void) {
    enum { LOCAL = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, SEEN = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, CACHED = VK_MEMORY_PROPERTY_HOST_CACHED_BIT };
    VkMemoryRequirements need;
    VkBuffer probe = buffer_of(64);
    if (!probe) return 1;
    vkGetBufferMemoryRequirements(device, probe, &need);
    vkDestroyBuffer(device, probe, NULL);
    int to = -1, back = -1;
    nplaces = 0;
    // Best is what only the card sees. Its own memory that the program sees as well is often a small window. A card without memory of
    // its own is as fast in that of the computer.
    for (int turn = 0; turn < 3; turn++) for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
        uint32_t flags = memory.memoryTypes[i].propertyFlags, heap = memory.memoryTypes[i].heapIndex;
        // Unknown flags stand for memory with rules of its own.
        if (!(need.memoryTypeBits >> i & 1) || flags & ~(uint32_t)(LOCAL | SEEN | CACHED)) continue;
        if (turn == (!(flags & LOCAL) ? 2 : flags & SEEN ? 1 : 0) && (sharing || !nplaces)) {
            int known = 0;
            for (uint32_t k = 0; k < nplaces; k++) known |= memory.memoryTypes[places[k]].heapIndex == heap;
            if (!known) places[nplaces++] = i;
        }
        if ((flags & SEEN) != SEEN) continue;
        if (to < 0 || (memory.memoryTypes[to].propertyFlags & LOCAL && !(flags & LOCAL))) to = (int)i;
        if (back < 0 || (!(memory.memoryTypes[back].propertyFlags & CACHED) && flags & CACHED)) back = (int)i;
    }
    sending = (uint32_t)to; fetching = (uint32_t)back;
    return !nplaces || to < 0;
}

// Opens `card`. Its driver may still refuse.
static int open_card(void) {
    VkPhysicalDeviceMaintenance3Properties sizes = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_3_PROPERTIES};
    VkPhysicalDeviceProperties2 p = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sizes};
    vkGetPhysicalDeviceProperties2(card, &p);
    vendor = p.properties.vendorID;
    sharing = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU || p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    largest = (size_t)sizes.maxMemoryAllocationSize;
    // Drivers and layers may want a few for themselves.
    most_blocks = p.properties.limits.maxMemoryAllocationCount - 64;
    memory = memory_of(card);
    uint32_t extensions = 0;
    VkExtensionProperties *each = NULL;
    budgets = 0;
    if (!vkEnumerateDeviceExtensionProperties(card, NULL, &extensions, NULL) && (each = malloc((extensions + 1) * sizeof *each)) && !vkEnumerateDeviceExtensionProperties(card, NULL, &extensions, each))
        for (uint32_t i = 0; i < extensions; i++) budgets |= !strcmp(each[i].extensionName, "VK_EXT_memory_budget");
    free(each);

    float priorities[QUEUES] = {.5f, .5f, .5f, .5f};
    uint32_t have = queues_of(card, &family);
    nqueues = have < QUEUES ? have : QUEUES;
    VkPhysicalDeviceTimelineSemaphoreFeatures semaphores = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES, NULL, 1};
    VkPhysicalDeviceBufferDeviceAddressFeatures addresses = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES, &semaphores, 1};
    VkDeviceQueueCreateInfo line = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family, .queueCount = nqueues, .pQueuePriorities = priorities};
    VkDeviceCreateInfo made = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &addresses, .queueCreateInfoCount = 1, .pQueueCreateInfos = &line};
    if (vkCreateDevice(card, &made, NULL, &device)) return 1;
#define FROM_DEVICE(type, name, args) if (!(name = (type(VKAPI *) args)vkGetDeviceProcAddr(device, #name))) return 1;
    VULKAN_DEVICE(FROM_DEVICE)
    for (uint32_t i = 0; i < nqueues; i++) vkGetDeviceQueue(device, family, i, &queues[i].queue);
    VkPushConstantRange args = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 128};
    VkPipelineLayoutCreateInfo shape = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &args};
    if (!choose_memory() && !vkCreatePipelineLayout(device, &shape, NULL, &layout)) return 0;
    vkDestroyDevice(device, NULL);
    return 1;
}

static int start(int asked) {
    void *lib = gpu_library(LOADER);
    PFN_vkVoidFunction(VKAPI *find)(VkInstance, const char *) = lib ? (PFN_vkVoidFunction(VKAPI *)(VkInstance, const char *))gpu_symbol(lib, "vkGetInstanceProcAddr") : NULL;
    VkInstance instance;
    if (!find) return 0;
#define FROM_LOADER(type, name, args) if (!(name = (type(VKAPI *) args)find(NULL, #name))) return 0;
    VULKAN_LOADER(FROM_LOADER)
    VkApplicationInfo about = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "bloodyframes", .apiVersion = VK_API_VERSION_1_2};
    VkInstanceCreateInfo with = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &about};
#ifdef _WIN32
    // Overlays and recorders put themselves between a program and the card, and where there are two cards some drivers hide one like this.
    int alone = !GetEnvironmentVariableA("VK_LOADER_LAYERS_DISABLE", NULL, 0) && SetEnvironmentVariableA("VK_LOADER_LAYERS_DISABLE", "~implicit~");
#endif
    int bad = vkCreateInstance(&with, NULL, &instance);
#ifdef _WIN32
    if (alone) SetEnvironmentVariableA("VK_LOADER_LAYERS_DISABLE", NULL);
#endif
    if (bad) return 0;
#define FROM_INSTANCE(type, name, args) if (!(name = (type(VKAPI *) args)find(instance, #name))) return 0;
    VULKAN_INSTANCE(FROM_INSTANCE)
    VkPhysicalDevice all[16];
    uint32_t n = 16;
    uint64_t worths[16];
    // More than 16 cards are cut off, which is no error.
    if (vkEnumeratePhysicalDevices(instance, &n, all) < 0) n = 0;
    for (uint32_t i = 0; i < n; i++) worths[i] = worth(all[i], asked);
    for (;;) {
        uint32_t best = 0;
        for (uint32_t i = 1; i < n; i++) if (worths[i] > worths[best]) best = i;
        if (!n || !worths[best]) break;
        card = all[best];
        if (!open_card()) return 1;
        worths[best] = 0;
    }
    vkDestroyInstance(instance, NULL);
    return 0;
}
static int enter(void) { return lost; }
static uint32_t brand(void) { return vendor; }
static size_t size(void) { return (size_t)memory.memoryHeaps[memory.memoryTypes[places[0]].heapIndex].size; }

// Kernels are compiled by the driver when they are used first.
static void *kernel(const char *ptx, const char *name) {
    (void)ptx;
    for (size_t i = 0; i < KERNELS; i++) if (!strcmp(bf_spirv[i].name, name)) return &kernels[i];
    return NULL;
}
static VkPipeline pipeline_of(Kernel *k) {
    lock(&making);
    if (!k->pipeline && !k->bad) {
        size_t i = (size_t)(k - kernels);
        VkShaderModuleCreateInfo code = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = bf_spirv[i].bytes, .pCode = bf_spirv[i].words};
        VkComputePipelineCreateInfo info = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = layout,
            .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .pName = "main"}};
        k->bad = failed(vkCreateShaderModule(device, &code, NULL, &info.stage.module));
        if (!k->bad) {
            k->bad = failed(vkCreateComputePipelines(device, NULL, 1, &info, NULL, &k->pipeline));
            vkDestroyShaderModule(device, info.stage.module, NULL);
        }
    }
    VkPipeline p = k->bad ? NULL : k->pipeline;
    unlock(&making);
    return p;
}

// Bytes of a heap that may still be taken.
static size_t room(uint32_t heap) {
    size_t all = (size_t)memory.memoryHeaps[heap].size, reserve = all / 8 < RESERVE ? all / 8 : RESERVE, limit = all / 4 * 3, used = taken[heap];
    if (budgets) {
        VkPhysicalDeviceMemoryBudgetPropertiesEXT now = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
        VkPhysicalDeviceMemoryProperties2 m = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &now};
        vkGetPhysicalDeviceMemoryProperties2(card, &m);
        if (now.heapBudget[heap]) { limit = (size_t)now.heapBudget[heap]; used = (size_t)now.heapUsage[heap]; }
    }
    return limit > used + reserve ? limit - used - reserve : 0;
}
// The number of the last block that begins at `at` or before, or -1.
static int64_t block_at(const Blocks *all, Dev at) {
    int64_t low = -1, high = all->n;
    while (high - low > 1) { int64_t middle = (low + high) / 2; if (all->list[middle].at <= at) low = middle; else high = middle; }
    return low;
}
static int add(Blocks *all, Block b) {
    if (all->n == all->cap) {
        uint32_t cap = all->cap ? all->cap * 2 : 64;
        Block *more = realloc(all->list, cap * sizeof *more);
        if (!more) return 1;
        all->list = more;
        all->cap = cap;
    }
    int64_t to = block_at(all, b.at) + 1;
    memmove(all->list + to + 1, all->list + to, (all->n - (size_t)to) * sizeof b);
    all->list[to] = b;
    all->n++;
    return 0;
}
static void destroy(Block b) {
    vkDestroyBuffer(device, b.buffer, NULL);
    vkFreeMemory(device, b.memory, NULL);
    taken[b.heap] -= b.n;
}
static void take_out(Blocks *all, int64_t at) {
    // A card that may still be at work keeps what it has.
    if (lost < 2) destroy(all->list[at]);
    all->n--;
    memmove(all->list + at, all->list + at + 1, (all->n - (size_t)at) * sizeof(Block));
}
// `n` bytes in memory of one type. `at` of the result is 0 when that fails. Only with the books held, as all above.
static Block make(Blocks *all, size_t n, uint32_t type, int mapped) {
    Block none = {0}, b = {.heap = memory.memoryTypes[type].heapIndex};
    if (lost || !n || n > largest || own.n + lent.n >= most_blocks || !(b.buffer = buffer_of(n))) return none;
    VkMemoryRequirements need;
    vkGetBufferMemoryRequirements(device, b.buffer, &need);
    VkMemoryAllocateFlagsInfo flags = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, .flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryAllocateInfo info = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .pNext = &flags, .allocationSize = need.size, .memoryTypeIndex = type};
    if (failed(vkAllocateMemory(device, &info, NULL, &b.memory))) { vkDestroyBuffer(device, b.buffer, NULL); return none; }
    b.n = (size_t)need.size;
    taken[b.heap] += b.n;
    void *host = NULL;
    VkBufferDeviceAddressInfo where = {.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = b.buffer};
    if (!failed(vkBindBufferMemory(device, b.buffer, b.memory, 0)) && !(mapped && failed(vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &host)))) b.at = vkGetBufferDeviceAddress(device, &where);
    b.host = host;
    if (b.at && !add(all, b)) return b;
    destroy(b);
    return none;
}

static Dev take(size_t n) {
    Block b = {0};
    lock(&books);
    for (uint32_t i = 0; i < nplaces && !b.at; i++) if (room(memory.memoryTypes[places[i]].heapIndex) >= n) b = make(&own, n, places[i], 0);
    unlock(&books);
    return b.at;
}
static void give(Dev at) {
    lock(&books);
    int64_t i = block_at(&own, at);
    if (i >= 0) take_out(&own, i);
    unlock(&books);
}
static void *host(size_t n, int back) {
    lock(&books);
    Block b = make(&lent, n, back ? fetching : sending, 1);
    unlock(&books);
    return b.host;
}
// The block of `host` that holds the byte at `at`. There are few of these.
static int64_t lent_at(const char *at) {
    for (uint32_t i = 0; i < lent.n; i++) if (at >= lent.list[i].host && at < lent.list[i].host + lent.list[i].n) return i;
    return -1;
}
static void host_give(void *at) {
    lock(&books);
    int64_t i = lent_at(at);
    if (i >= 0) take_out(&lent, i);
    unlock(&books);
}
static Dev seen(const void *at) {
    lock(&books);
    int64_t i = sharing ? lent_at(at) : -1;
    Dev where = i < 0 ? 0 : lent.list[i].at + (Dev)((const char *)at - lent.list[i].host);
    unlock(&books);
    return where;
}

static void barrier(VkCommandBuffer list, VkFlags from, VkFlags wrote, VkFlags to, VkFlags reads) {
    VkMemoryBarrier all = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = wrote, .dstAccessMask = reads};
    vkCmdPipelineBarrier(list, from, to, 0, 1, &all, 0, NULL, 0, NULL);
}
// Sends the list off.
static int leave(Stream *s) {
    if (!s->length) return 0;
    VkCommandBuffer list = s->lists[s->used++];
    s->length = 0;
    s->pixels = 0;
    if (failed(vkEndCommandBuffer(list))) return 1;
    uint64_t count = s->sent + 1;
    VkTimelineSemaphoreSubmitInfo counted = {.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .signalSemaphoreValueCount = 1, .pSignalSemaphoreValues = &count};
    VkSubmitInfo info = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .pNext = &counted, .commandBufferCount = 1, .pCommandBuffers = &list, .signalSemaphoreCount = 1, .pSignalSemaphores = &s->through};
    lock(&queues[s->queue].lock);
    int bad = failed(vkQueueSubmit(queues[s->queue].queue, 1, &info, NULL));
    unlock(&queues[s->queue].lock);
    if (!bad) s->sent = count;
    return bad;
}
// The list for one more command, which will see what all before it wrote. NULL when that fails.
static VkCommandBuffer next(Stream *s) {
    if (lost || ((s->length == FULL || s->pixels >= HEAVY) && leave(s))) return NULL;
    if (!s->length) {
        if (s->used == s->have) {
            VkCommandBuffer *more = realloc(s->lists, (s->have + 1) * sizeof *more);
            if (!more) return NULL;
            s->lists = more;
            VkCommandBufferAllocateInfo one = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = s->pool, .commandBufferCount = 1};
            if (failed(vkAllocateCommandBuffers(device, &one, &s->lists[s->have]))) return NULL;
            s->have++;
        }
        VkCommandBufferBeginInfo once = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        if (failed(vkBeginCommandBuffer(s->lists[s->used], &once))) return NULL;
    }
    s->length++;
    VkFlags both = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, writes = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier(s->lists[s->used], both, writes, both, writes | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT);
    return s->lists[s->used];
}

static void *stream_open(void) {
    Stream *s = calloc(1, sizeof *s);
    VkCommandPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family};
    VkSemaphoreTypeCreateInfo counting = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE};
    VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &counting};
    if (!s) return NULL;
    if (!failed(vkCreateCommandPool(device, &pool, NULL, &s->pool))) {
        if (!failed(vkCreateSemaphore(device, &semaphore, NULL, &s->through))) {
            lock(&books);
            s->queue = next_queue++ % nqueues;
            unlock(&books);
            return s;
        }
        vkDestroyCommandPool(device, s->pool, NULL);
    }
    free(s);
    return NULL;
}
static int stream_wait(void *stream) {
    Stream *s = stream;
    int bad = leave(s);
    VkSemaphoreWaitInfo info = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, .semaphoreCount = 1, .pSemaphores = &s->through, .pValues = &s->sent};
    if (lost || failed(vkWaitSemaphores(device, &info, PATIENCE)) || failed(vkResetCommandPool(device, s->pool, 0))) return 1;
    s->used = 0;
    return bad;
}
static void stream_close(void *stream) {
    Stream *s = stream;
    if (lost < 2) {
        vkDestroySemaphore(device, s->through, NULL);
        vkDestroyCommandPool(device, s->pool, NULL);
    }
    free(s->lists);
    free(s);
}

// Copies between the card's memory at `at` and the computer's at `host`.
static VkCommandBuffer copy(Stream *s, Dev at, const char *host, size_t n, int back) {
    VkBuffer from = NULL, to = NULL;
    VkBufferCopy part = {.size = n};
    lock(&books);
    int64_t i = block_at(&own, at), k = lent_at(host);
    if (i >= 0 && k >= 0 && at + n <= own.list[i].at + own.list[i].n && host + n <= lent.list[k].host + lent.list[k].n) {
        from = lent.list[k].buffer; part.srcOffset = (VkDeviceSize)(host - lent.list[k].host);
        to = own.list[i].buffer; part.dstOffset = at - own.list[i].at;
    }
    unlock(&books);
    VkCommandBuffer list = from ? next(s) : NULL;
    if (list && back) vkCmdCopyBuffer(list, to, from, 1, &(VkBufferCopy){part.dstOffset, part.srcOffset, n});
    else if (list) vkCmdCopyBuffer(list, from, to, 1, &part);
    return list;
}
static int up(void *stream, Dev to, const void *from, size_t n) { return n && !copy(stream, to, from, n, 0); }
static int down(void *stream, void *to, Dev from, size_t n) {
    VkCommandBuffer list = copy(stream, from, to, n, 1);
    if (list) barrier(list, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
    return !list;
}
static int clear(void *stream, Dev at, size_t n) {
    Block b = {0};
    lock(&books);
    int64_t i = block_at(&own, at);
    if (i >= 0) b = own.list[i];
    unlock(&books);
    VkCommandBuffer list = b.at && at + n <= b.at + b.n ? next(stream) : NULL;
    if (list) vkCmdFillBuffer(list, b.buffer, at - b.at, n, 0);
    return !list;
}
static int run(void *stream, void *kernel, uint32_t w, uint32_t h, uint32_t n, const uint64_t *args) {
    Stream *s = stream;
    VkPipeline pipeline = n <= 16 ? pipeline_of(kernel) : NULL;
    VkCommandBuffer list = pipeline ? next(s) : NULL;
    if (!list) return 1;
    s->pixels += (uint64_t)w * h;
    vkCmdBindPipeline(list, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdPushConstants(list, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, n * 8, args);
    vkCmdDispatch(list, (w + GROUP - 1) / GROUP, (h + GROUP - 1) / GROUP, 1);
    return 0;
}

const Maker gpu_vulkan = {"vulkan", start, enter, brand, size, kernel, take, give, host, host_give, seen, stream_open, stream_close, up, down, clear, run, stream_wait, NULL, NULL};
