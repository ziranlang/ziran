/* The runner defines LINUX_ARGUMENTS for each malformed argument case. */
#include <ziran_linux.h>
#include <zx.h>

static zx_value previous;

static zx_value detach(void) {
  zxv_method0(zx_get(previous, "buffer"), "transfer");
  return zx(0);
}

static zx_value reject(void) {
  zxv_throw(zx("descriptor throw"));
  return zx(0);
}

int main(void) {
  previous = zxv_new_bytes(zx(8));
  zx_value descriptor = zx_props("buffer", zxv_new_bytes(zx(8)));
  zxv_define_property(descriptor, zx("offset"), zx_props("get", zxv_callback(detach)));
  zx_value throwing = zx_props("buffer", zxv_new_bytes(zx(8)));
  zxv_define_property(throwing, zx("offset"), zx_props("get", zxv_callback(reject)));
  zx_linux_syscall(zx("getpid"), LINUX_ARGUMENTS);
  return 0;
}
