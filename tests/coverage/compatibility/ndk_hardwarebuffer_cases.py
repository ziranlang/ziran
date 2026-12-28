"""Check Android hardware buffer metadata, references and CPU-visible storage."""

FORMATS = (
    ('R8G8B8A8_UNORM', 17, 9, 4),
    ('R5G6B5_UNORM', 63, 5, 2),
    ('BLOB', 4096, 1, 1),
)


def declarations():
    yield '''#include <android/hardware_buffer.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

static const uint64_t reading = AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN;
static const uint64_t writing = AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN;

static int unlock_buffer(AHardwareBuffer *b, int asynchronous) {
    int32_t fd = -2;
    if (AHardwareBuffer_unlock(b, asynchronous ? &fd : NULL)) return 0;
    if (!asynchronous || fd == -1) return 1;
    if (fd < 0) return 0;
    struct pollfd fence = {fd, POLLIN, 0};
    int ready = poll(&fence, 1, 2000);
    return !close(fd) && ready == 1 && (fence.revents & POLLIN) &&
           !(fence.revents & (POLLNVAL | POLLERR));
}

static unsigned char sample_byte(uint32_t x, uint32_t y, int channel, int changed) {
    return (unsigned char)(x * 37 + y * 13 + channel * 71 + (changed ? 109 : 17));
}

/* Ignore allocator-specific row padding. Check every byte of each logical
 * pixel, including pixels outside the caller's promised dirty rectangle. */
static int pixels(AHardwareBuffer *b, const AHardwareBuffer_Desc *d, int bytes,
                  const ARect *region, int write, int asynchronous) {
    void *address = NULL;
    if (AHardwareBuffer_lock(b, write ? writing : reading, -1, write ? region : NULL, &address)) return 0;
    int ok = address != NULL;
    unsigned char *data = address;
    for (uint32_t y = 0; ok && y < d->height; ++y) {
        for (uint32_t x = 0; ok && x < d->width; ++x) {
            int inside = region && (int)x >= region->left && (int)x < region->right &&
                         (int)y >= region->top && (int)y < region->bottom;
            if (write && region && !inside) continue;
            size_t base = ((size_t)y * d->stride + x) * bytes;
            for (int c = 0; c < bytes; ++c) {
                unsigned char value = sample_byte(x, y, c, inside);
                if (write) data[base + c] = value;
                else if (data[base + c] != value) ok = 0;
            }
        }
    }
    return unlock_buffer(b, asynchronous) && ok;
}

enum { DESCRIPTION, RETAIN, RECTANGLE, FENCE, NON_CPU };
static int roundtrip(uint32_t format, uint32_t width, uint32_t height, int bytes, int mode) {
    AHardwareBuffer_Desc req = {width, height, 1, format, reading | writing, 0xffffffffu, 0, 0};
    AHardwareBuffer *b = NULL;
    if (AHardwareBuffer_allocate(&req, &b) || !b) return 0;
    AHardwareBuffer_Desc d;
    memset(&d, 0xa5, sizeof(d));
    AHardwareBuffer_describe(b, &d);
    int ok = d.width == width && d.height == height && d.layers == 1 && d.format == format &&
             d.usage == req.usage && !d.rfu0 && !d.rfu1 && d.stride != req.stride &&
             (format == AHARDWAREBUFFER_FORMAT_BLOB || d.stride >= width);
    if (ok && mode == NON_CPU) {
        void *address = NULL;
        int status = AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE, -1, NULL, &address);
        if (!status) AHardwareBuffer_unlock(b, NULL);
        ok = status == -EINVAL;
    }
    if (ok && mode != DESCRIPTION) {
        ok = pixels(b, &d, bytes, NULL, 1, mode == FENCE);
        if (ok && mode == RETAIN) {
            AHardwareBuffer_acquire(b);
            AHardwareBuffer_acquire(b);
            AHardwareBuffer_release(b);
            AHardwareBuffer_release(b);
        }
        if (ok) ok = pixels(b, &d, bytes, NULL, 0, 0);
        if (ok && mode == RECTANGLE) {
            ARect r = {2, height > 1 ? 1 : 0, (int32_t)width - 2, height > 1 ? (int32_t)height - 1 : 1};
            ok = pixels(b, &d, bytes, &r, 1, 0) && pixels(b, &d, bytes, &r, 0, 0);
        }
    }
    AHardwareBuffer_release(b);
    return ok;
}

static int transfer(uint32_t format, uint32_t width, uint32_t height, int bytes,
                    int type, int release_sender) {
    int pair[2];
    if (socketpair(AF_UNIX, type | SOCK_NONBLOCK, 0, pair)) return 0;
    AHardwareBuffer_Desc req = {width, height, 1, format, reading | writing, 0, 0, 0};
    AHardwareBuffer_Desc sent = {0}, received = {0};
    AHardwareBuffer *a = NULL, *b = NULL;
    int ok = !AHardwareBuffer_allocate(&req, &a) && a;
    if (ok) {
        AHardwareBuffer_describe(a, &sent);
        ok = sent.width == width && sent.height == height && sent.format == format &&
             sent.layers == 1 && sent.usage == req.usage &&
             (format == AHARDWAREBUFFER_FORMAT_BLOB || sent.stride >= width) &&
             pixels(a, &sent, bytes, NULL, 1, 0) && !AHardwareBuffer_sendHandleToUnixSocket(a, pair[0]);
    }
    if (a && release_sender) {
        AHardwareBuffer_release(a);
        a = NULL;
    }
    if (ok) ok = !AHardwareBuffer_recvHandleFromUnixSocket(pair[1], &b) && b;
    int closed = !close(pair[0]);
    if (close(pair[1]) || !closed) ok = 0;
    if (ok) {
        AHardwareBuffer_describe(b, &received);
        ok = received.width == sent.width && received.height == sent.height &&
             received.layers == sent.layers && received.format == sent.format &&
             received.usage == sent.usage && received.stride == sent.stride &&
             !received.rfu0 && !received.rfu1 && pixels(b, &received, bytes, NULL, 0, 0);
    }
    ARect r = {1, 0, (int32_t)width - 1, (int32_t)height};
    if (ok && !release_sender) ok = pixels(b, &received, bytes, &r, 1, 0);
    if (b) AHardwareBuffer_release(b);
    if (ok && !release_sender) ok = pixels(a, &sent, bytes, &r, 0, 0);
    if (a) AHardwareBuffer_release(a);
    return ok;
}'''


def checks():
    for label, change in (
        ('reserved 32-bit field', 'req.rfu0 = 1;'),
        ('reserved 64-bit field', 'req.rfu1 = (uint64_t)1 << 40;'),
        ('multi-row blob', 'req.height = 2;'),
        ('protected CPU read', 'req.usage = reading | AHARDWAREBUFFER_USAGE_PROTECTED_CONTENT;'),
        ('protected CPU write', 'req.usage = writing | AHARDWAREBUFFER_USAGE_PROTECTED_CONTENT;'),
    ):
        yield 'AHardwareBuffer_allocate', label, f'''
            AHardwareBuffer_Desc req = {{4096, 1, 1, AHARDWAREBUFFER_FORMAT_BLOB, reading | writing, 0, 0, 0}};
            AHardwareBuffer *b = NULL;
            {change}
            ok = AHardwareBuffer_allocate(&req, &b) == -EINVAL && !b;
            if (b) AHardwareBuffer_release(b);'''
    for format_name, width, height, bytes_per_pixel in FORMATS:
        for name, label, mode in (
            ('describe', 'dimensions, usage and allocator stride', 'DESCRIPTION'),
            ('acquire', 'contents survive two balanced releases', 'RETAIN'),
            ('lock', 'bounded partial write and full readback', 'RECTANGLE'),
            ('lock', 'non-CPU access rejected before valid mapping', 'NON_CPU'),
            ('unlock', 'completion fence then readback', 'FENCE'),
        ):
            yield 'AHardwareBuffer_' + name, f'{format_name} {label}', (
                f'ok = roundtrip(AHARDWAREBUFFER_FORMAT_{format_name}, {width}, {height}, '
                f'{bytes_per_pixel}, {mode});')
        for kind in ('SOCK_STREAM', 'SOCK_DGRAM', 'SOCK_SEQPACKET'):
            for name, label, release in (
                ('sendHandleToUnixSocket', 'sender released before receive', 1),
                ('recvHandleFromUnixSocket', 'receiver writes visible after release', 0),
            ):
                yield 'AHardwareBuffer_' + name, f'{format_name} {kind} {label}', (
                    f'ok = transfer(AHARDWAREBUFFER_FORMAT_{format_name}, {width}, {height}, '
                    f'{bytes_per_pixel}, {kind}, {release});')
