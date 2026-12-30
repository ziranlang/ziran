"""Exercise API 28 synchronously with no playback device or network input."""

from hashlib import sha256
from struct import pack


# Digests of all 256 byte values in order, decoded independently by FFmpeg
# to little-endian signed 16-bit PCM. The probe needs no external decoder.
PCM = {
    'alaw': 'e04788d110e58ff8c70c93b8480190d973e3b67876b6119abbaec766cc75c174',
    'mlaw': '3dab54339e520bb2c924826e3b72a917a2b612e9fd12fc867500f1d983a75827',
}


def samples(law):
    # Reconstruct the positive half of the quantizer from its segment bases
    # and spacings, then place both signs in transmitted codeword order.
    result = [0] * 256
    if law == 'alaw':
        bases = (8, 264, 528, 1056, 2112, 4224, 8448, 16896)
        steps = (16, 16, 32, 64, 128, 256, 512, 1024)
        mask = 0xd5
    else:
        bases = (0, 132, 396, 924, 1980, 4092, 8316, 16764)
        steps = (8, 16, 32, 64, 128, 256, 512, 1024)
        mask = 0xff
    for segment, (base, step) in enumerate(zip(bases, steps)):
        for interval in range(16):
            i = (16 * segment + interval) ^ mask
            result[i] = base + interval * step
            result[i ^ 128] = -result[i]
    data = pack('<256h', *result)
    if sha256(data).hexdigest() != PCM[law]:
        raise ValueError(f'Changed G.711 {law} reference')
    return data


OBSERVATIONS = {
    'createDecoderByType': 'MIME selects the matching decoded waveform',
    'createCodecByName': 'reopen the reported component and decode a new packet',
    'getName': 'independent names identify a reusable component',
    'configure': 'settings survive destruction of the input format',
    'getInputFormat': 'compressed MIME, channels and rate',
    'start': 'fresh writable inputs after starting the decoder',
    'dequeueInputBuffer': 'two different inputs before returning either',
    'getInputBuffer': 'independent input ranges with reported capacities',
    'queueInputBuffer': 'submit a nonzero slice with a timestamp beyond 32 bits',
    'dequeueOutputBuffer': 'empty wait, packet metadata and separate end of stream',
    'getOutputBuffer': 'every transmitted codeword expands to the expected PCM',
    'getOutputFormat': 'decoded audio format after first packet',
    'getBufferFormat': 'PCM format bound to the dequeued output',
    'releaseOutputBuffer': 'recycle more packets than fit in the output pool',
    'flush': 'discard old packets and restart timestamps',
    'stop': 'configure the stopped component again and decode',
}


def declarations():
    yield '#include <media/NdkMediaCodec.h>'
    for law in PCM:
        yield 'static const uint8_t ' + law + '[] = {' + ','.join(map(str, samples(law))) + '};'
    yield 'typedef struct { int ' + ', '.join(OBSERVATIONS) + '; } Results;'
    yield '''
static Results observed[2];
static int format_is(AMediaFormat *f, const char *mime, int channels) {
    const char *type = NULL;
    int32_t n = 0, rate = 0;
    int ok = f && AMediaFormat_getString(f, "mime", &type) && !strcmp(type, mime) &&
             AMediaFormat_getInt32(f, "sample-rate", &rate) && rate == 8000 &&
             AMediaFormat_getInt32(f, "channel-count", &n) && n == channels;
    if (f) AMediaFormat_delete(f);
    return ok;
}
static int setup(AMediaCodec *c, const char *mime, int channels) {
    AMediaFormat *f = AMediaFormat_new();
    if (!f) return 0;
    AMediaFormat_setString(f, "mime", mime);
    AMediaFormat_setInt32(f, "sample-rate", 8000);
    AMediaFormat_setInt32(f, "channel-count", channels);
    media_status_t status = AMediaCodec_configure(c, f, NULL, NULL, 0);
    AMediaFormat_delete(f);
    return status == AMEDIA_OK;
}
/* A timeout or an unrelated status never qualifies as a packet. */
static ssize_t next_output(AMediaCodec *c, AMediaCodecBufferInfo *info) {
    for (int i = 0; i < 40; ++i) {
        ssize_t index = AMediaCodec_dequeueOutputBuffer(c, info, 25000);
        if (index != AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED &&
            index != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED &&
            index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) return index;
    }
    return -1;
}
static int feed(AMediaCodec *c, int seed, int64_t time, int flags, int offset) {
    ssize_t i = AMediaCodec_dequeueInputBuffer(c, 500000);
    if (i < 0) return 0;
    size_t size = 0;
    uint8_t *p = AMediaCodec_getInputBuffer(c, i, &size);
    if (!p || size < 263) return 0;
    /* Android 9 can expose the previous offset again on a recycled input.
     * Exercise a nonzero offset on the last packet before stop or EOS. */
    memset(p, 173, offset);
    for (int j = 0; j < 256; ++j) p[offset + j] = (uint8_t)(seed + j);
    return AMediaCodec_queueInputBuffer(c, i, offset, 256, time, flags) == AMEDIA_OK;
}
static int verify(AMediaCodec *c, ssize_t index, const AMediaCodecBufferInfo *info,
                  const uint8_t *pcm, int seed, int64_t time) {
    if (index < 0 || info->size != 512 || info->offset || info->presentationTimeUs != time) return 0;
    uint8_t *out = AMediaCodec_getOutputBuffer(c, index, NULL);
    if (!out) return 0;
    for (int j = 0; j < 512; ++j) if (out[j] != pcm[(j + 2 * seed) % 512]) return 0;
    return 1;
}
static int cycle(AMediaCodec *c, const uint8_t *pcm, int seed, int64_t time, int flags, int offset) {
    if (!feed(c, seed, time, flags, offset)) return 0;
    AMediaCodecBufferInfo info;
    ssize_t i = next_output(c, &info);
    return verify(c, i, &info, pcm, seed, time) && AMediaCodec_releaseOutputBuffer(c, i, false) == AMEDIA_OK;
}
static void exercise(int law) {
    Results *r = &observed[law];
    const char *mime = law ? "audio/g711-mlaw" : "audio/g711-alaw";
    const uint8_t *pcm = law ? mlaw : alaw;
    int channels = law + 1;
    AMediaCodec *c = AMediaCodec_createDecoderByType(mime);
    if (!c) return;
    char *name = NULL, *other = NULL;
    if (AMediaCodec_getName(c, &name) != AMEDIA_OK || !name || !*name) goto done;
    if (AMediaCodec_getName(c, &other) != AMEDIA_OK || !other) goto done;
    r->getName = name != other && !strcmp(name, other);
    AMediaCodec_releaseName(c, other);
    if (!setup(c, mime, channels)) goto done;
    r->getInputFormat = format_is(AMediaCodec_getInputFormat(c), mime, channels);
    if (AMediaCodec_start(c) != AMEDIA_OK) goto done;
    AMediaCodecBufferInfo info;
    ssize_t empty = AMediaCodec_dequeueOutputBuffer(c, &info, 1000);
    for (int j = 0; j < 4 && (empty == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED ||
         empty == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED); ++j) {
        empty = AMediaCodec_dequeueOutputBuffer(c, &info, 1000);
    }
    if (empty != AMEDIACODEC_INFO_TRY_AGAIN_LATER) goto done;
    ssize_t first = AMediaCodec_dequeueInputBuffer(c, 500000);
    ssize_t second = AMediaCodec_dequeueInputBuffer(c, 500000);
    if (first < 0 || second < 0 || first == second) goto done;
    r->dequeueInputBuffer = 1;
    size_t a = 0, b = 0;
    uint8_t *x = AMediaCodec_getInputBuffer(c, first, &a);
    uint8_t *y = AMediaCodec_getInputBuffer(c, second, &b);
    if (!x || !y || x == y || a < 263 || b < 263) goto done;
    x[0] = 93;
    y[0] = 173;
    r->getInputBuffer = x[0] == 93 && y[0] == 173;
    r->start = r->getInputBuffer;
    for (int j = 0; j < 256; ++j) x[j] = (uint8_t)j;
    int64_t pts = 5000000123LL;
    if (AMediaCodec_queueInputBuffer(c, first, 0, 256, pts, 0)) goto done;
    ssize_t index = next_output(c, &info);
    if (index < 0) goto done;
    r->getOutputFormat = format_is(AMediaCodec_getOutputFormat(c), "audio/raw", channels);
    r->getBufferFormat = format_is(AMediaCodec_getBufferFormat(c, index), "audio/raw", channels);
    r->configure = r->getInputFormat && r->getOutputFormat;
    r->getOutputBuffer = verify(c, index, &info, pcm, 0, pts);
    r->queueInputBuffer = r->getOutputBuffer && info.presentationTimeUs == pts;
    r->createDecoderByType = r->getOutputBuffer;
    if (AMediaCodec_releaseOutputBuffer(c, index, false)) goto done;
    memset(y, 0, 256);
    if (AMediaCodec_queueInputBuffer(c, second, 0, 256, pts + 1, 0)) goto done;
    if (AMediaCodec_flush(c)) goto done;
    r->flush = cycle(c, pcm, 71, 500, 0, 0);
    if (!r->flush) goto done;
    for (int n = 1; n <= 8; ++n) {
        int flags = n == 8 ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0;
        if (!cycle(c, pcm, 17 * n, 500 + n * 32000, flags, flags ? 7 : 0)) goto done;
    }
    r->releaseOutputBuffer = 1;
    index = next_output(c, &info);
    if (index < 0) goto done;
    r->dequeueOutputBuffer = info.size == 0 && (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
    if (AMediaCodec_releaseOutputBuffer(c, index, false)) goto done;
    if (AMediaCodec_stop(c) || !setup(c, mime, channels) || AMediaCodec_start(c)) goto done;
    r->stop = cycle(c, pcm, 59, 9000, 0, 7);
    if (AMediaCodec_stop(c)) goto done;
    AMediaCodec *named = AMediaCodec_createCodecByName(name);
    if (named) {
        r->createCodecByName = setup(named, mime, channels) && !AMediaCodec_start(named) &&
                               cycle(named, pcm, 83, 34000, 0, 7);
        if (AMediaCodec_delete(named)) abort();
    }
done:
    if (name) AMediaCodec_releaseName(c, name);
    if (AMediaCodec_delete(c)) abort();
}'''


def checks():
    for method, label in OBSERVATIONS.items():
        for law, prefix in enumerate(('A-law mono', 'mu-law stereo')):
            run = f'exercise({law}); ' if method == 'createDecoderByType' else ''
            yield 'AMediaCodec_' + method, prefix + ' ' + label, run + f'ok = observed[{law}].{method};'
    for method, match in [('isRecoverable', 2), ('isTransient', 1)]:
        name = 'AMediaCodecActionCode_' + method
        for code in (-1, 0, 1, 2, 3, 2147483647):
            yield name, f'action code {code}', f'ok = {name}({code}) == {int(code == match)};'
