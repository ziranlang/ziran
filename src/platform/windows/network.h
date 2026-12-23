#ifndef ZIRAN_WINDOWS_NETWORK_H
#define ZIRAN_WINDOWS_NETWORK_H
#include <winsock2.h>
#include <iphlpapi.h>
#include <stdlib.h>

/* As on POSIX, an active adapter with an address says nothing about Internet
 * reachability. Return -1 when Windows could not list its adapters. */
static inline int zx_network_connected(void) {
  const ULONG skipped = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                        GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_SKIP_FRIENDLY_NAME;
  IP_ADAPTER_ADDRESSES *adapters = NULL;
  ULONG size = 16384, status = ERROR_BUFFER_OVERFLOW;
  /* The list can grow between two calls. */
  for (int i = 0; i < 4 && status == ERROR_BUFFER_OVERFLOW; i++) {
    free(adapters);
    adapters = malloc(size);
    if (!adapters) {
      return -1;
    }
    status = GetAdaptersAddresses(AF_UNSPEC, skipped, NULL, adapters, &size);
  }
  int connected = status == ERROR_SUCCESS || status == ERROR_NO_DATA ? 0 : -1;
  for (IP_ADAPTER_ADDRESSES *item = status == ERROR_SUCCESS ? adapters : NULL; item;
       item = item->Next) {
    if (item->IfType != IF_TYPE_SOFTWARE_LOOPBACK &&
        item->OperStatus == IfOperStatusUp && item->FirstUnicastAddress) {
      connected = 1;
      break;
    }
  }
  free(adapters);
  return connected;
}

#endif
