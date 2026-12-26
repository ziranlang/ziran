/* Fresh-process AMD Vulkan cost floor, not a compiler GPU backend.
 * Includes real host/device round trips but no shader/pipeline/compute work. */
#define _POSIX_C_SOURCE 200809L
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return 1000.0 * t.tv_sec + t.tv_nsec / 1e6;
}

static void checked(VkResult result, const char *call) {
  if (result != VK_SUCCESS) {
    fprintf(stderr, "%s: Vulkan result %d\n", call, result);
    exit(1);
  }
}

#define check(call) checked((call), #call)

typedef struct {
  VkBuffer buffer;
  VkDeviceMemory memory;
  void *mapped;
} Buffer;

static Buffer buffer(VkDevice device, VkPhysicalDevice physical, size_t bytes,
                     VkMemoryPropertyFlags flags) {
  Buffer result = {0};
  VkBufferCreateInfo create = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                               .size = bytes,
                               .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                        VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                               .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  check(vkCreateBuffer(device, &create, NULL, &result.buffer));
  VkMemoryRequirements requirements;
  vkGetBufferMemoryRequirements(device, result.buffer, &requirements);
  VkPhysicalDeviceMemoryProperties properties;
  vkGetPhysicalDeviceMemoryProperties(physical, &properties);
  uint32_t type = 0;
  while (type < properties.memoryTypeCount &&
         (!(requirements.memoryTypeBits & (1u << type)) ||
          (properties.memoryTypes[type].propertyFlags & flags) != flags)) {
    type++;
  }
  if (type == properties.memoryTypeCount) {
    fprintf(stderr, "required Vulkan memory type unavailable\n");
    exit(1);
  }
  VkMemoryAllocateInfo allocation = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                     .allocationSize = requirements.size,
                                     .memoryTypeIndex = type};
  check(vkAllocateMemory(device, &allocation, NULL, &result.memory));
  check(vkBindBufferMemory(device, result.buffer, result.memory, 0));
  if (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
    check(vkMapMemory(device, result.memory, 0, bytes, 0, &result.mapped));
  }
  return result;
}

static void release(VkDevice device, Buffer b) {
  if (b.mapped) {
    vkUnmapMemory(device, b.memory);
  }
  vkDestroyBuffer(device, b.buffer, NULL);
  vkFreeMemory(device, b.memory, NULL);
}

static void quoted(const char *text) {
  putchar('"');
  for (; *text; text++) {
    if (*text == '"' || *text == '\\') {
      putchar('\\');
    }
    if ((unsigned char)*text < 32) {
      printf("\\u%04x", (unsigned char)*text);
    } else {
      putchar(*text);
    }
  }
  putchar('"');
}

int main(int argc, char **argv) {
  unsigned wanted = argc > 1 ? (unsigned)strtoul(argv[1], NULL, 10) : 0;
  double started = now();
  VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                           .pApplicationName = "Ziran GPU cost floor",
                           .apiVersion = VK_API_VERSION_1_0};
  VkInstanceCreateInfo instance_info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                        .pApplicationInfo = &app};
  VkInstance instance;
  check(vkCreateInstance(&instance_info, NULL, &instance));
  uint32_t count = 0;
  check(vkEnumeratePhysicalDevices(instance, &count, NULL));
  VkPhysicalDevice *devices = calloc(count, sizeof *devices);
  check(vkEnumeratePhysicalDevices(instance, &count, devices));
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkPhysicalDeviceProperties properties = {0};
  unsigned found = 0;
  for (uint32_t i = 0; i < count; i++) {
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    if (properties.vendorID == 0x1002 &&
        (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
         properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) &&
        found++ == wanted) {
      physical = devices[i];
      break;
    }
  }
  free(devices);
  if (!physical) {
    vkDestroyInstance(instance, NULL);
    return 77;
  }
  double discovered = now();
  uint32_t families;
  vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, NULL);
  VkQueueFamilyProperties *queues = calloc(families, sizeof *queues);
  vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, queues);
  uint32_t family = 0;
  while (family < families && !(queues[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) {
    family++;
  }
  free(queues);
  if (family == families) {
    fprintf(stderr, "AMD device lacks compute queue\n");
    return 1;
  }
  float priority = 1;
  VkDeviceQueueCreateInfo queue_info = {.sType =
                                            VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                        .queueFamilyIndex = family,
                                        .queueCount = 1,
                                        .pQueuePriorities = &priority};
  VkDeviceCreateInfo device_info = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                                    .queueCreateInfoCount = 1,
                                    .pQueueCreateInfos = &queue_info};
  VkDevice device;
  check(vkCreateDevice(physical, &device_info, NULL, &device));
  VkQueue queue;
  vkGetDeviceQueue(device, family, 0, &queue);
  VkCommandPoolCreateInfo pool_info = {.sType =
                                           VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                       .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
                                       .queueFamilyIndex = family};
  VkCommandPool pool;
  check(vkCreateCommandPool(device, &pool_info, NULL, &pool));
  double ready = now();
  printf("{\"device\":");
  quoted(properties.deviceName);
  printf(",\"vendor\":%u,\"device_id\":%u,\"discovery_ms\":%.6f,"
         "\"device_ms\":%.6f,\"setup_ms\":%.6f,\"transfers\":[",
         properties.vendorID, properties.deviceID, discovered - started,
         ready - discovered, ready - started);
  const size_t sizes[] = {262144, 4194304, 16777216};
  for (unsigned i = 0; i < 3; i++) {
    size_t size = sizes[i];
    double before_buffers = now();
    VkMemoryPropertyFlags host =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    Buffer upload = buffer(device, physical, size, host);
    Buffer download = buffer(device, physical, size, host);
    Buffer local = buffer(device, physical, size, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    memset(upload.mapped, 0x5a, size);
    memset(download.mapped, 0, size);
    VkCommandBufferAllocateInfo allocate = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1};
    VkCommandBuffer command;
    check(vkAllocateCommandBuffers(device, &allocate, &command));
    VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    check(vkBeginCommandBuffer(command, &begin));
    VkBufferCopy copy = {.size = size};
    vkCmdCopyBuffer(command, upload.buffer, local.buffer, 1, &copy);
    VkBufferMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
                                     .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                                     .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
                                     .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                     .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                     .buffer = local.buffer,
                                     .size = VK_WHOLE_SIZE};
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 1, &barrier, 0,
                         NULL);
    vkCmdCopyBuffer(command, local.buffer, download.buffer, 1, &copy);
    barrier.buffer = download.buffer;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_HOST_BIT, 0, 0, NULL, 1, &barrier, 0, NULL);
    check(vkEndCommandBuffer(command));
    double before_transfer = now();
    VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                           .commandBufferCount = 1,
                           .pCommandBuffers = &command};
    check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
    check(vkQueueWaitIdle(queue));
    double after_transfer = now();
    if (memcmp(upload.mapped, download.mapped, size)) {
      fprintf(stderr, "GPU round trip corrupted bytes\n");
      return 1;
    }
    printf("%s{\"bytes\":%zu,\"prepare_ms\":%.6f,\"roundtrip_ms\":%.6f,"
           "\"valid\":true}",
           i ? "," : "", size, before_transfer - before_buffers,
           after_transfer - before_transfer);
    vkFreeCommandBuffers(device, pool, 1, &command);
    release(device, upload);
    release(device, download);
    release(device, local);
  }
  double before_destroy = now();
  vkDestroyCommandPool(device, pool, NULL);
  vkDestroyDevice(device, NULL);
  vkDestroyInstance(instance, NULL);
  double finished = now();
  printf("],\"teardown_ms\":%.6f,\"elapsed_ms\":%.6f}\n", finished - before_destroy,
         finished - started);
  return 0;
}
