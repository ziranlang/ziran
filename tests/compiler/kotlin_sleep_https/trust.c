/* Test-only CA selection for the Linux HTTP provider. libcurl uses its compiled
 * bundle independently of the curl CLI's environment variables. */
#define _GNU_SOURCE
#include <curl/curl.h>
#include <dlfcn.h>
#include <stdlib.h>

CURL *curl_easy_init(void) {
  CURL *(*init)(void) = dlsym(RTLD_NEXT, "curl_easy_init");
  const char *ca = getenv("SLEEP_TEST_CA");
  if (!init || !ca || !*ca) {
    abort();
  }
  CURL *handle = init();
  if (handle && (curl_easy_setopt(handle, CURLOPT_CAINFO, ca) != CURLE_OK ||
                 curl_easy_setopt(handle, CURLOPT_CAPATH, (char *)NULL) != CURLE_OK)) {
    curl_easy_cleanup(handle);
    return NULL;
  }
  return handle;
}
