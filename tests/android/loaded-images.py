#!/usr/bin/env python3
"""Android image flags follow resources appended at run time (packaged assets).

The host once sized them at startup, so an appended image id read heap memory:
on armv7 Jungle's resource 85 looked loaded and gpuImage threw. Run the host's
accessor under AddressSanitizer while the resource table grows after attach,
and with --ndk also as a static armeabi-v7a binary under qemu-arm.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
host = (ROOT / 'src/platform/android/zx_host.c').read_text()
helper = re.search(r'static unsigned char \*loaded_image\(uint32_t id\) \{.*?\n\}\n', host, re.S).group()
slots = re.search(r'static int \*image_slot\(int resource\) \{.*?\n\}\n', host, re.S).group()
outside = host.replace(helper, '')
assert not re.search(r'loaded_images\s*\[', outside), 'index loaded flags only through loaded_image()'
HARNESS = r'''
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct { struct { uint32_t resource_count; } program; } machine;
static jmp_buf failed;
static const char *message;
static void zx_error(const char *text) { message = text; longjmp(failed, 1); }
static void assert_runtime_owner(void) {}
static unsigned char *loaded_images;
static uint32_t loaded_capacity;
static int *dynamic_images;
static size_t dynamic_capacity;
#include "helper.h"
#define CHECK(x) do { if (!(x)) { printf("failed: %s\n", #x); return 1; } } while (0)
int main(void) {
  /* Attach sizes the flags from the image's own resources. */
  machine.program.resource_count = 48;
  loaded_images = calloc(48, 1);
  loaded_capacity = 48;
  *loaded_image(3) = 1;
  machine.program.resource_count = 90; /* assets appended 42 resources */
  CHECK(*loaded_image(85) == 0);
  *loaded_image(85) = 1;
  CHECK(*loaded_image(85) == 1 && *loaded_image(3) == 1 && loaded_capacity == 90);
  CHECK(*loaded_image(60) == 0);
  if (!setjmp(failed)) {
    loaded_image(90);
    CHECK(0);
  }
  CHECK(!strcmp(message, "invalid image resource"));
  /* Detach frees the flags; attaching again sees appended resources unloaded. */
  free(loaded_images);
  loaded_images = calloc(90, 1);
  loaded_capacity = 90;
  CHECK(*loaded_image(85) == 0);
  free(loaded_images);
  /* A gallery shows many images of a provider at once; places are used again. */
  for (int id = -1; id >= -200; id--) {
    int *slot = image_slot(id);
    CHECK(slot && !*slot);
    *slot = id;
  }
  for (int id = -1; id >= -200; id--) {
    CHECK(*image_slot(id) == id);
  }
  size_t capacity = dynamic_capacity;
  *image_slot(-7) = 0;
  int *again = image_slot(-300);
  CHECK(!*again);
  *again = -300;
  CHECK(dynamic_capacity == capacity && *image_slot(-300) == -300);
  free(dynamic_images);
  puts("loaded image flags grow with appended resources, and places for images of providers with the scene");
  return 0;
}
'''
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--ndk', type=Path, help='Also run an armeabi-v7a build with this NDK')
args = parser.parse_args()
with tempfile.TemporaryDirectory(prefix='ziran-loaded-images-') as scratch:
    work = Path(scratch)
    (work / 'helper.h').write_text(helper + slots)
    (work / 'main.c').write_text(HARNESS)
    subprocess.run(['cc', '-std=gnu11', '-g', '-fsanitize=address,undefined', '-Wall', '-Werror',
                    '-I', work, work / 'main.c', '-o', work / 'check'], check=True)
    print(subprocess.run([work / 'check'], check=True, capture_output=True, text=True).stdout.strip())
    if args.ndk:
        clang = next(args.ndk.glob('toolchains/llvm/prebuilt/*/bin/clang'))
        subprocess.run([clang, '--target=armv7a-linux-androideabi21', '-static', '-std=gnu11', '-O2',
                        '-Wall', '-Werror', '-I', work, work / 'main.c', '-o', work / 'check-armv7'],
                       check=True)
        # Static armv7 bionic needs PIDs below 65536: run in a private PID namespace.
        armv7 = subprocess.run(['unshare', '-Urpf', 'qemu-arm', work / 'check-armv7'],
                               check=True, capture_output=True, text=True)
        print('armeabi-v7a:', armv7.stdout.strip())
