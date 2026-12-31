"""Exercise Android's CPU producer and image queue using actual RGBA frames."""

import sys

import ndk_io
import ndk_mappings
import ndk_readiness

SUITES = (sys.modules[__name__],)
INPUTS = (ndk_io, ndk_mappings, ndk_readiness)
MODULE_INPUTS = tuple(dict.fromkeys((*ndk_mappings.MODULE_INPUTS, *ndk_readiness.MODULE_INPUTS)))


def declarations():
    yield '''#include <media/NdkImageReader.h>
#include <android/native_window.h>
#include <android/hardware_buffer.h>
#include <poll.h>
#include <unistd.h>

/* Keep a single queue alive across observations. The producer reports its
 * stride in pixels, while the consumer reports its row stride in bytes. */
struct report {
    int created, width, height, format, limit, window, win_width, win_height, win_format;
    int locked, posted, empty, next, latest, full, recycled, closed, drained, margin, replaced, exhausted;
    int image_width, image_height, image_format, crop, timestamp, planes, pixel, row, data, hardware;
    int async_empty, async_next, async_latest, async_full, async_drained;
    int bad_pixel, bad_row, bad_data;
};

static uint8_t channel(int x, int y, int c, int seed) {
    return (uint8_t)(x * 17 + y * 47 + c * 59 + seed * 31);
}

static int produce(ANativeWindow *w, int width, int height, int seed, struct report *r) {
    ANativeWindow_Buffer b = {0};
    if (ANativeWindow_lock(w, &b, NULL)) return 0;
    int valid = b.bits && b.width == width && b.height == height && b.stride >= width &&
                b.format == AIMAGE_FORMAT_RGBA_8888;
    if (valid) {
        uint8_t *data = b.bits;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                for (int c = 0; c < 4; ++c)
                    data[4 * (y * b.stride + x) + c] = channel(x, y, c, seed);
    }
    int posted = ANativeWindow_unlockAndPost(w) == 0;
    if (valid) ++r->locked;
    if (valid && posted) ++r->posted;
    return valid && posted;
}

static int pixels(AImage *img, int width, int height, int seed) {
    int32_t row = 0, pixel = 0;
    uint8_t *data = NULL;
    int n = 0;
    if (AImage_getPlaneRowStride(img, 0, &row) || row < width * 4 ||
        AImage_getPlanePixelStride(img, 0, &pixel) || pixel != 4 ||
        AImage_getPlaneData(img, 0, &data, &n) || !data ||
        (int64_t)n < (int64_t)(height - 1) * row + width * pixel) return 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (int c = 0; c < 4; ++c)
                if (data[y * row + x * pixel + c] != channel(x, y, c, seed)) return 0;
    return 1;
}

static void inspect(AImage *img, int width, int height, struct report *r) {
    int32_t value = 0, row = 0;
    AImageCropRect rect = {0};
    int64_t t = 0, again = 0;
    r->image_width = !AImage_getWidth(img, &value) && value == width;
    r->image_height = !AImage_getHeight(img, &value) && value == height;
    r->image_format = !AImage_getFormat(img, &value) && value == AIMAGE_FORMAT_RGBA_8888;
    r->crop = !AImage_getCropRect(img, &rect) && !rect.left && !rect.top &&
              rect.right == width && rect.bottom == height;
    r->timestamp = !AImage_getTimestamp(img, &t) && t > 0 && !AImage_getTimestamp(img, &again) && t == again;
    r->planes = !AImage_getNumberOfPlanes(img, &value) && value == 1;
    r->pixel = !AImage_getPlanePixelStride(img, 0, &value) && value == 4;
    r->row = !AImage_getPlaneRowStride(img, 0, &row) && row >= width * 4;
    r->data = pixels(img, width, height, 1);
    uint8_t *data = NULL;
    int length = 0;
    r->bad_pixel = AImage_getPlanePixelStride(img, 1, &value) == AMEDIA_ERROR_INVALID_PARAMETER;
    r->bad_row = AImage_getPlaneRowStride(img, -1, &value) == AMEDIA_ERROR_INVALID_PARAMETER;
    r->bad_data = AImage_getPlaneData(img, 1, &data, &length) == AMEDIA_ERROR_INVALID_PARAMETER;
    AHardwareBuffer *buffer = NULL;
    if (!AImage_getHardwareBuffer(img, &buffer) && buffer) {
        AHardwareBuffer_Desc d = {0};
        AHardwareBuffer_describe(buffer, &d);
        r->hardware = d.width == (uint32_t)width && d.height == (uint32_t)height && d.layers == 1 &&
                      d.format == AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM && d.stride * 4 == (uint32_t)row;
    }
}

static int ready(int fence) {
    if (fence < 0) return fence == -1;
    struct pollfd fd = {fence, POLLIN, 0};
    int signaled = poll(&fd, 1, 3000) == 1 && (fd.revents & POLLIN);
    return close(fence) == 0 && signaled;
}

static void exercise(int width, int height, int explicit_usage, struct report *r) {
    AImageReader *reader = NULL;
    int format = AIMAGE_FORMAT_RGBA_8888;
    media_status_t status = explicit_usage ?
        AImageReader_newWithUsage(width, height, format, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, 2, &reader) :
        AImageReader_new(width, height, format, 2, &reader);
    if (status != AMEDIA_OK || !reader) return;
    int32_t v = 0;
    r->width = !AImageReader_getWidth(reader, &v) && v == width;
    r->height = !AImageReader_getHeight(reader, &v) && v == height;
    r->format = !AImageReader_getFormat(reader, &v) && v == format;
    r->limit = !AImageReader_getMaxImages(reader, &v) && v == 2;
    r->created = r->width && r->height && r->format && r->limit;
    ANativeWindow *w = NULL, *again = NULL;
    AImage *a = NULL, *b = NULL, *extra = NULL;
    r->window = !AImageReader_getWindow(reader, &w) && w &&
                !AImageReader_getWindow(reader, &again) && w == again;
    if (!r->window) goto done;
    r->win_width = ANativeWindow_getWidth(w) == width;
    r->win_height = ANativeWindow_getHeight(w) == height;
    r->win_format = ANativeWindow_getFormat(w) == format;
    r->empty = AImageReader_acquireNextImage(reader, &extra) == AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE;
    if (!r->empty || !produce(w, width, height, 1, r)) goto done;
    if (AImageReader_acquireNextImage(reader, &a) || !a) goto done;
    inspect(a, width, height, r);
    if (!produce(w, width, height, 2, r)) goto done;
    if (AImageReader_acquireNextImage(reader, &b) || !b) goto done;
    r->next = r->data && pixels(b, width, height, 2) && pixels(a, width, height, 1);
    r->full = AImageReader_acquireNextImage(reader, &extra) == AMEDIA_IMGREADER_MAX_IMAGES_ACQUIRED;
    AImage_delete(a);
    a = NULL;
    if (!r->full || !produce(w, width, height, 3, r) || AImageReader_acquireNextImage(reader, &a) || !a) goto done;
    r->recycled = pixels(a, width, height, 3) && pixels(b, width, height, 2);
    AImage_delete(a);
    AImage_delete(b);
    a = NULL;
    b = NULL;
    if (!produce(w, width, height, 4, r) || !produce(w, width, height, 5, r) ||
        AImageReader_acquireLatestImage(reader, &a) || !a) goto done;
    r->latest = pixels(a, width, height, 5);
    r->drained = AImageReader_acquireLatestImage(reader, &extra) == AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE;
    /* A held frame survives replacement of a pending CPU window post. */
    if (!produce(w, width, height, 6, r) || !produce(w, width, height, 7, r) ||
        AImageReader_acquireNextImage(reader, &b) || !b) goto done;
    r->replaced = pixels(b, width, height, 7) && pixels(a, width, height, 5);
    AImage_delete(b);
    b = NULL;
    r->exhausted = AImageReader_acquireNextImage(reader, &extra) == AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE;
    if (!r->exhausted || !produce(w, width, height, 8, r) ||
        AImageReader_acquireLatestImage(reader, &b) || !b) goto done;
    r->margin = pixels(b, width, height, 8) && pixels(a, width, height, 5);
    AImage_delete(b);
    b = NULL;
    AImage_delete(a);
    a = NULL;
    int fence = -2;
    r->async_empty = AImageReader_acquireNextImageAsync(reader, &extra, &fence) ==
                     AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE && !extra;
    if (!r->async_empty || !produce(w, width, height, 9, r)) goto done;
    fence = -2;
    if (AImageReader_acquireNextImageAsync(reader, &a, &fence) || !a || !ready(fence)) goto done;
    r->async_next = pixels(a, width, height, 9);
    if (!produce(w, width, height, 10, r) || !produce(w, width, height, 11, r)) goto done;
    fence = -2;
    if (AImageReader_acquireLatestImageAsync(reader, &b, &fence) || !b || !ready(fence)) goto done;
    r->async_latest = pixels(b, width, height, 11) && pixels(a, width, height, 9);
    r->async_full = AImageReader_acquireNextImageAsync(reader, &extra, &fence) ==
                    AMEDIA_IMGREADER_MAX_IMAGES_ACQUIRED && !extra;
    AImage_delete(b);
    b = NULL;
    if (!r->async_full) goto done;
    r->async_drained = AImageReader_acquireLatestImageAsync(reader, &extra, &fence) ==
                       AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE && !extra;
    AImageReader_delete(reader);
    reader = NULL;
    r->closed = AImage_getWidth(a, &v) == AMEDIA_ERROR_INVALID_OBJECT;
done:
    if (extra) AImage_delete(extra);
    if (a) AImage_delete(a);
    if (b) AImage_delete(b);
    if (reader) AImageReader_delete(reader);
}'''


def checks():
    for suffix, arg in [('width', '0, 7, AIMAGE_FORMAT_RGBA_8888, 2'),
                        ('height', '9, -1, AIMAGE_FORMAT_RGBA_8888, 2'),
                        ('limit', '9, 7, AIMAGE_FORMAT_RGBA_8888, 0')]:
        yield 'AImageReader_new', 'reject invalid ' + suffix, f'''
            AImageReader *r = NULL;
            media_status_t status = AImageReader_new({arg}, &r);
            ok = status == AMEDIA_ERROR_INVALID_PARAMETER;
            if (status == AMEDIA_OK && r) AImageReader_delete(r);'''
    for i, label in enumerate(('23 by 11 default', '32 by 14 explicit CPU read')):
        def check(name, field, condition):
            return name, label + ', ' + condition, f'ok = reports[{i}].{field};'
        yield check('AImageReader_newWithUsage' if i else 'AImageReader_new', 'created', 'reader configuration')
        for prop in ('Width', 'Height', 'Format'):
            yield check('AImageReader_get' + prop, prop.lower(), 'configured ' + prop.lower())
            yield check('ANativeWindow_get' + prop, 'win_' + prop.lower(), 'producer ' + prop.lower())
            yield check('AImage_get' + prop, 'image_' + prop.lower(), 'acquired ' + prop.lower())
        yield check('AImageReader_getMaxImages', 'limit', 'two outstanding frames')
        yield check('AImageReader_getWindow', 'window', 'same borrowed producer')
        yield check('ANativeWindow_lock', 'locked == 11', 'eleven writable buffers with valid stride')
        yield check('ANativeWindow_unlockAndPost', 'posted == 11', 'eleven frames posted')
        yield check('AImageReader_acquireNextImage', 'empty', 'empty queue')
        yield check('AImageReader_acquireNextImage', 'next', 'sequential reads and stable earlier frame')
        yield check('AImageReader_acquireNextImage', 'full', 'acquisition limit')
        yield check('AImage_delete', 'recycled', 'released slot reusable while second image held')
        yield check('AImageReader_acquireLatestImage', 'latest', 'newest pixel values')
        yield check('AImageReader_acquireLatestImage', 'drained', 'older image discarded')
        yield check('AImageReader_acquireLatestImage', 'margin', 'one free slot preserves the held frame')
        yield check('AImageReader_acquireNextImage', 'replaced', 'CPU post replaces the pending frame')
        yield check('AImageReader_acquireNextImage', 'exhausted', 'no superseded frame remains')
        yield check('AImageReader_acquireNextImageAsync', 'async_empty', 'empty queue')
        yield check('AImageReader_acquireNextImageAsync', 'async_next', 'CPU pixels after acquire fence')
        yield check('AImageReader_acquireLatestImageAsync', 'async_latest', 'newest ready frame and stable held pixels')
        yield check('AImageReader_acquireNextImageAsync', 'async_full', 'acquisition limit')
        yield check('AImageReader_acquireLatestImageAsync', 'async_drained', 'no superseded frame remains')
        yield check('AImageReader_delete', 'closed', 'outstanding image invalidated')
        yield check('AImage_getCropRect', 'crop', 'exclusive full frame bounds')
        yield check('AImage_getTimestamp', 'timestamp', 'stable positive producer time')
        yield check('AImage_getNumberOfPlanes', 'planes', 'single packed plane')
        yield check('AImage_getPlanePixelStride', 'pixel', 'four channels')
        yield check('AImage_getPlanePixelStride', 'bad_pixel', 'reject second plane')
        yield check('AImage_getPlaneRowStride', 'row', 'stride in bytes')
        yield check('AImage_getPlaneRowStride', 'bad_row', 'reject negative plane')
        yield check('AImage_getPlaneData', 'data', 'all logical pixels including last row')
        yield check('AImage_getPlaneData', 'bad_data', 'reject second plane')
        yield check('AImage_getHardwareBuffer', 'hardware', 'matching buffer shape and stride')


def groups():
    return ndk_io.groups(SUITES)


LIBRARIES = {name: 'libnativewindow.so' if name.startswith('ANativeWindow_') else 'libmediandk.so'
             for name in groups()}


def program():
    entry = 'int main(void) {'
    return ndk_io.program(SUITES).replace(entry, entry + '''
    struct report reports[2] = {0};
    exercise(23, 11, 0, &reports[0]);
    exercise(32, 14, 1, &reports[1]);''')


def parse(text):
    return ndk_io.parse(text, SUITES)
