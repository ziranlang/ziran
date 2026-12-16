#ifndef ZIRAN_POSIX_NETWORK_H
#define ZIRAN_POSIX_NETWORK_H
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>

/* An active, addressed interface says nothing about Internet reachability.
 * Return -1 when the host could not enumerate its interfaces. */
static inline int zx_network_connected(void) {
  struct ifaddrs *interfaces = NULL;
  if (getifaddrs(&interfaces)) {
    return -1;
  }
  int connected = 0;
  for (struct ifaddrs *item = interfaces; item; item = item->ifa_next) {
    if (!item->ifa_addr || !(item->ifa_flags & IFF_UP) ||
        (item->ifa_flags & IFF_LOOPBACK)) {
      continue;
    }
    int family = item->ifa_addr->sa_family;
    if (family == AF_INET || family == AF_INET6) {
      connected = 1;
      break;
    }
  }
  freeifaddrs(interfaces);
  return connected;
}

#endif
