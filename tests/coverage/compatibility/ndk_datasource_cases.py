"""Check API 28 media source callbacks through a real PCM consumer."""

from struct import pack


# TRAILING bytes outside the RIFF extent permit one full 2 KiB cache fill
# at the last packet boundary. They must never appear in the packet.
# More than one WAV packet. Each stream has different bytes at every position.
FRAMES = 16384 + 71
RATE = 8000


def declarations():
    yield '#include <media/NdkMediaDataSource.h>'
    yield '#include <media/NdkMediaExtractor.h>'
    yield '#include <pthread.h>'
    header = pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + 2 * FRAMES, b'WAVE', b'fmt ', 16,
                  1, 1, RATE, 2 * RATE, 2, 16, b'data', 2 * FRAMES)
    yield 'static const uint8_t header[] = {' + ','.join(map(str, header)) + '};'
    yield f'enum {{ BYTES = {2 * FRAMES}, FIRST = 32768, TRAILING = 2048 - (BYTES - FIRST) }};'
    yield '''
/* Android may dispatch callbacks from another thread. Synchronize the
 * observations without making any assumption about the number of reads. */
typedef struct {
    unsigned seed;
    size_t trailing, limit;
    int reached_end;
    int reads, sizes, unknown_sizes, closes, wrong;
} Stream;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int observe(int *count, int increment) {
    if (pthread_mutex_lock(&lock)) abort();
    *count += increment;
    int n = *count;
    if (pthread_mutex_unlock(&lock)) abort();
    return n;
}
static uint8_t value(unsigned seed, size_t i) {
    return (uint8_t)(seed + 31 * i + i / 251);
}
static ssize_t supply(void *opaque, off64_t offset, void *buffer, size_t n) {
    Stream *s = opaque;
    uint8_t *out = buffer;
    observe(&s->reads, 1);
    if (!n) return 0;
    size_t extent = sizeof header + BYTES + s->trailing;
    if (offset < 0 || offset >= (off64_t)extent) {
        observe(&s->reached_end, 1);
        return -1;
    }
    size_t pos = (size_t)offset, left = extent - pos;
    if (s->limit && n > s->limit) n = s->limit;
    if (n > left) n = left;
    for (size_t i = 0; i < n; ++i, ++pos)
        out[i] = pos < sizeof header ? header[pos] : value(s->seed, pos - sizeof header);
    return (ssize_t)n;
}
static ssize_t unavailable(void *opaque, off64_t offset, void *buffer, size_t n) {
    Stream *s = opaque;
    observe(&s->wrong, 1);
    return -1;
}
static ssize_t length(void *opaque) {
    Stream *s = opaque;
    observe(&s->sizes, 1);
    return sizeof header + BYTES + s->trailing;
}
static ssize_t unknown(void *opaque) {
    Stream *s = opaque;
    observe(&s->unknown_sizes, 1);
    return -1;
}
static void finish(void *opaque) {
    Stream *s = opaque;
    observe(&s->closes, 1);
}
static void unexpected(void *opaque) {
    Stream *s = opaque;
    observe(&s->wrong, 1);
}
static AMediaDataSource *settings(Stream *s) {
    AMediaDataSource *src = AMediaDataSource_new();
    if (!src) abort();
    AMediaDataSource_setUserdata(src, s);
    AMediaDataSource_setReadAt(src, supply);
    AMediaDataSource_setGetSize(src, length);
    AMediaDataSource_setClose(src, finish);
    return src;
}
static AMediaExtractor *bind_stream(AMediaDataSource *src) {
    AMediaExtractor *e = AMediaExtractor_new();
    if (!e || AMediaExtractor_setDataSourceCustom(e, src) != AMEDIA_OK) abort();
    return e;
}
static int packet(AMediaExtractor *e, unsigned seed, size_t start, size_t n) {
    static uint8_t out[FIRST + 2];
    out[0] = 191;
    out[n + 1] = 93;
    if (AMediaExtractor_readSampleData(e, out + 1, n) != (ssize_t)n ||
        out[0] != 191 || out[n + 1] != 93) return 0;
    for (size_t i = 0; i < n; ++i) if (out[i + 1] != value(seed, start + i)) return 0;
    return 1;
}
static int missing_tail(AMediaExtractor *e, Stream *s) {
    uint8_t tail[BYTES - FIRST];
    return AMediaExtractor_readSampleData(e, tail, sizeof tail) == -1 && observe(&s->reached_end, 0);
}
static int first(AMediaExtractor *e, Stream *s) {
    return AMediaExtractor_selectTrack(e, 0) == AMEDIA_OK && packet(e, s->seed, 0, FIRST);
}'''


def check(name, label, body):
    return name, label, '''
        Stream a = {37}, b = {143};
        AMediaDataSource *src = settings(&a);
        AMediaExtractor *e = NULL;
        ''' + body + '''
        if (e && AMediaExtractor_delete(e) != AMEDIA_OK) return 82;
        if (src) AMediaDataSource_delete(src);'''


def checks():
    yield check('AMediaDataSource_new', 'independent live streams', '''
        AMediaDataSource *other = settings(&b);
        AMediaExtractor *second = bind_stream(other);
        e = bind_stream(src);
        ok = src != other && first(e, &a) && first(second, &b) && first(e, &a);
        if (AMediaExtractor_delete(second) != AMEDIA_OK) return 83;
        AMediaDataSource_delete(other);''')
    yield check('AMediaDataSource_setUserdata', 'last userdata reaches reads and close', '''
        AMediaDataSource_setUserdata(src, &b);
        e = bind_stream(src);
        ok = first(e, &b) && observe(&b.reads, 0) > 0 && !observe(&a.reads, 0);
        if (AMediaExtractor_delete(e) != AMEDIA_OK) return 84;
        e = NULL;
        ok = ok && observe(&b.closes, 0) == 1 && !observe(&a.closes, 0);''')
    yield check('AMediaDataSource_setUserdata', 'bindings preserve distinct userdata', '''
        e = bind_stream(src);
        AMediaDataSource_setUserdata(src, &b);
        AMediaExtractor *second = bind_stream(src);
        ok = first(second, &b) && first(e, &a);
        if (AMediaExtractor_delete(second) != AMEDIA_OK) return 85;
        ok = ok && !observe(&a.closes, 0) && observe(&b.closes, 0) == 1;''')
    yield check('AMediaDataSource_setReadAt', 'read callback replaced before binding', '''
        AMediaDataSource_setReadAt(src, unavailable);
        AMediaDataSource_setReadAt(src, supply);
        e = bind_stream(src);
        ok = first(e, &a) && !observe(&a.wrong, 0) && observe(&a.reads, 0) > 0;''')
    yield check('AMediaDataSource_setReadAt', 'snapshot survives changes and handle deletion', '''
        a.trailing = TRAILING;
        e = bind_stream(src);
        AMediaDataSource_setReadAt(src, unavailable);
        AMediaDataSource_delete(src);
        src = NULL;
        ok = first(e, &a) && AMediaExtractor_advance(e) && packet(e, a.seed, FIRST, BYTES-FIRST) &&
             !observe(&a.wrong, 0) && !observe(&a.closes, 0);''')
    yield check('AMediaDataSource_setReadAt', 'read error rejects source', '''
        AMediaDataSource_setReadAt(src, unavailable);
        e = AMediaExtractor_new();
        ok = e && AMediaExtractor_setDataSourceCustom(e, src) == AMEDIA_ERROR_UNKNOWN &&
             observe(&a.wrong, 0) > 0 && !AMediaExtractor_getTrackCount(e);''')
    yield check('AMediaDataSource_setGetSize', 'cleared handler prevents API 28 reads', '''
        AMediaDataSource_setGetSize(src, NULL);
        e = AMediaExtractor_new();
        ok = e && AMediaExtractor_setDataSourceCustom(e, src) == AMEDIA_ERROR_UNKNOWN &&
             !observe(&a.reads, 0) && !AMediaExtractor_getTrackCount(e);''')
    for callback, count, unused in (('length', 'sizes', 'unknown_sizes'), ('unknown', 'unknown_sizes', 'sizes')):
        yield check('AMediaDataSource_setGetSize', callback + ' reported by selected callback', f'''
            a.trailing = TRAILING;
            AMediaDataSource_setGetSize(src, {callback});
            e = bind_stream(src);
            ok = first(e, &a) && observe(&a.{count}, 0) > 0 && !observe(&a.{unused}, 0) &&
                 AMediaExtractor_advance(e) &&
                 packet(e, a.seed, FIRST, BYTES-FIRST);''')
    yield check('AMediaDataSource_setClose', 'latest close handler selected', '''
        AMediaDataSource_setClose(src, unexpected);
        AMediaDataSource_setClose(src, finish);
        e = bind_stream(src);
        AMediaDataSource_setClose(src, unexpected);
        if (AMediaExtractor_delete(e) != AMEDIA_OK) return 86;
        e = NULL;
        ok = observe(&a.closes, 0) == 1 && !observe(&a.wrong, 0);''')
    yield check('AMediaDataSource_setClose', 'optional handler cleared', '''
        AMediaDataSource_setClose(src, NULL);
        e = bind_stream(src);
        ok = first(e, &a);
        if (AMediaExtractor_delete(e) != AMEDIA_OK) return 87;
        e = NULL;
        ok = ok && !observe(&a.closes, 0);''')
    yield check('AMediaExtractor_setDataSourceCustom', 'reuse after a failed bind', '''
        e = AMediaExtractor_new();
        AMediaDataSource_setReadAt(src, unavailable);
        ok = e && AMediaExtractor_setDataSourceCustom(e, src) == AMEDIA_ERROR_UNKNOWN;
        AMediaDataSource_setUserdata(src, &b);
        AMediaDataSource_setReadAt(src, supply);
        ok = ok && AMediaExtractor_setDataSourceCustom(e, src) == AMEDIA_OK &&
             first(e, &b) && !observe(&a.closes, 0);''')
    yield check('AMediaExtractor_setDataSourceCustom', 'two packets and end of stream', '''
        a.trailing = TRAILING;
        e = bind_stream(src);
        ok = AMediaExtractor_getTrackCount(e) == 1 && first(e, &a) &&
             AMediaExtractor_advance(e) && AMediaExtractor_getSampleTime(e) == 2048000 &&
             packet(e, a.seed, FIRST, BYTES-FIRST) && AMediaExtractor_advance(e) &&
             !AMediaExtractor_advance(e) && AMediaExtractor_getSampleTime(e) == -1 &&
             AMediaExtractor_seekTo(e, 0, AMEDIAEXTRACTOR_SEEK_NEXT_SYNC) == AMEDIA_OK &&
             packet(e, a.seed, 0, FIRST);''')
    yield check('AMediaExtractor_setDataSourceCustom', 'seek and replay cached packet', '''
        a.trailing = TRAILING;
        e = bind_stream(src);
        ok = first(e, &a) && AMediaExtractor_seekTo(e, 2000000, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC) == AMEDIA_OK &&
             packet(e, a.seed, 32000, BYTES-32000);
        int reads = observe(&a.reads, 0);
        ok = ok && packet(e, a.seed, 32000, BYTES-32000) && reads == observe(&a.reads, 0) &&
             AMediaExtractor_seekTo(e, 0, AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC) == AMEDIA_OK &&
             packet(e, a.seed, 0, FIRST);''')
    yield check('AMediaExtractor_setDataSourceCustom', 'second source rejected without replacing first', '''
        e = bind_stream(src);
        AMediaDataSource_setUserdata(src, &b);
        ok = AMediaExtractor_setDataSourceCustom(e, src) == AMEDIA_ERROR_UNKNOWN && first(e, &a) && !observe(&b.reads, 0);''')
    yield check('AMediaExtractor_delete', 'close without selecting a track', '''
        e = bind_stream(src);
        ok = !observe(&a.closes, 0);
        if (AMediaExtractor_delete(e) != AMEDIA_OK) return 89;
        ok = ok && observe(&a.closes, 0) == 1;
        e = NULL;''')
    yield check('AMediaExtractor_delete', 'each consumer closes after the settings handle is gone', '''
        e = bind_stream(src);
        AMediaExtractor *other = bind_stream(src);
        AMediaDataSource_delete(src);
        src = NULL;
        ok = !observe(&a.closes, 0) && first(other, &a) && first(e, &a);
        if (AMediaExtractor_delete(other) || AMediaExtractor_delete(e)) return 88;
        e = NULL;
        ok = ok && observe(&a.closes, 0) == 2;''')

    # Android 9 reads ahead on a small miss. Reaching callback EOF (-1)
    # before that fill completes discards the partial transfer. Keep both
    # the exact unpadded sources and successful packet and replay checks.
    yield check('AMediaDataSource_setReadAt', 'unpadded snapshot reaches callback EOF after deletion', '''
        e = bind_stream(src);
        AMediaDataSource_setReadAt(src, unavailable);
        AMediaDataSource_delete(src);
        src = NULL;
        ok = first(e, &a) && AMediaExtractor_advance(e) &&
             missing_tail(e, &a) && !observe(&a.wrong, 0) && !observe(&a.closes, 0);''')
    for callback, count in (('length', 'sizes'), ('unknown', 'unknown_sizes')):
        yield check('AMediaDataSource_setGetSize', callback + ' with unpadded final packet', f'''
            AMediaDataSource_setGetSize(src, {callback});
            e = bind_stream(src);
            ok = first(e, &a) && observe(&a.{count}, 0) && AMediaExtractor_advance(e) &&
                 missing_tail(e, &a);''')
    yield check('AMediaExtractor_setDataSourceCustom', 'unpadded tail has no second timestamp', '''
        e = bind_stream(src);
        ok = first(e, &a) && AMediaExtractor_advance(e) && AMediaExtractor_getSampleTime(e) == -1 &&
             observe(&a.reached_end, 0);''')
    yield check('AMediaExtractor_setDataSourceCustom', 'seek into unpadded tail reaches end of stream', '''
        e = bind_stream(src);
        ok = first(e, &a) &&
             AMediaExtractor_seekTo(e, 2000000, AMEDIAEXTRACTOR_SEEK_CLOSEST_SYNC) == AMEDIA_ERROR_END_OF_STREAM &&
             observe(&a.reached_end, 0);''')
    yield check('AMediaDataSource_setReadAt', 'one byte short of a full cache fill', '''
        a.trailing = TRAILING - 1;
        e = bind_stream(src);
        ok = first(e, &a) && AMediaExtractor_advance(e) &&
             missing_tail(e, &a);''')
    yield check('AMediaDataSource_setReadAt', 'short transfers fill the cache and preserve packet limits', '''
        a.trailing = TRAILING;
        a.limit = 503;
        e = bind_stream(src);
        ok = first(e, &a) && AMediaExtractor_advance(e) && packet(e, a.seed, FIRST, BYTES-FIRST) &&
             AMediaExtractor_advance(e) && !AMediaExtractor_advance(e);''')
