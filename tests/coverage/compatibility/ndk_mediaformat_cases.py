"""Typed metadata and exported key strings from the API 28 media NDK."""

# Literal key spellings observed on the Moto, including mixed case and punctuation.
KEYS = {
    'AMEDIAFORMAT_KEY_AAC_DRC_ATTENUATION_FACTOR': 'aac-drc-cut-level',
    'AMEDIAFORMAT_KEY_AAC_DRC_BOOST_FACTOR': 'aac-drc-boost-level',
    'AMEDIAFORMAT_KEY_AAC_DRC_HEAVY_COMPRESSION': 'aac-drc-heavy-compression',
    'AMEDIAFORMAT_KEY_AAC_DRC_TARGET_REFERENCE_LEVEL': 'aac-target-ref-level',
    'AMEDIAFORMAT_KEY_AAC_ENCODED_TARGET_LEVEL': 'aac-encoded-target-level',
    'AMEDIAFORMAT_KEY_AAC_MAX_OUTPUT_CHANNEL_COUNT': 'aac-max-output-channel_count',
    'AMEDIAFORMAT_KEY_AAC_PROFILE': 'aac-profile',
    'AMEDIAFORMAT_KEY_AAC_SBR_MODE': 'aac-sbr-mode',
    'AMEDIAFORMAT_KEY_AUDIO_SESSION_ID': 'audio-session-id',
    'AMEDIAFORMAT_KEY_BITRATE_MODE': 'bitrate-mode',
    'AMEDIAFORMAT_KEY_BIT_RATE': 'bitrate',
    'AMEDIAFORMAT_KEY_CAPTURE_RATE': 'capture-rate',
    'AMEDIAFORMAT_KEY_CHANNEL_COUNT': 'channel-count',
    'AMEDIAFORMAT_KEY_CHANNEL_MASK': 'channel-mask',
    'AMEDIAFORMAT_KEY_COLOR_FORMAT': 'color-format',
    'AMEDIAFORMAT_KEY_COLOR_RANGE': 'color-range',
    'AMEDIAFORMAT_KEY_COLOR_STANDARD': 'color-standard',
    'AMEDIAFORMAT_KEY_COLOR_TRANSFER': 'color-transfer',
    'AMEDIAFORMAT_KEY_COMPLEXITY': 'complexity',
    'AMEDIAFORMAT_KEY_CSD': 'csd',
    'AMEDIAFORMAT_KEY_CSD_0': 'csd-0',
    'AMEDIAFORMAT_KEY_CSD_1': 'csd-1',
    'AMEDIAFORMAT_KEY_CSD_2': 'csd-2',
    'AMEDIAFORMAT_KEY_DISPLAY_CROP': 'crop',
    'AMEDIAFORMAT_KEY_DISPLAY_HEIGHT': 'display-height',
    'AMEDIAFORMAT_KEY_DISPLAY_WIDTH': 'display-width',
    'AMEDIAFORMAT_KEY_DURATION': 'durationUs',
    'AMEDIAFORMAT_KEY_FLAC_COMPRESSION_LEVEL': 'flac-compression-level',
    'AMEDIAFORMAT_KEY_FRAME_RATE': 'frame-rate',
    'AMEDIAFORMAT_KEY_GRID_COLUMNS': 'grid-cols',
    'AMEDIAFORMAT_KEY_GRID_ROWS': 'grid-rows',
    'AMEDIAFORMAT_KEY_HDR_STATIC_INFO': 'hdr-static-info',
    'AMEDIAFORMAT_KEY_HEIGHT': 'height',
    'AMEDIAFORMAT_KEY_INTRA_REFRESH_PERIOD': 'intra-refresh-period',
    'AMEDIAFORMAT_KEY_IS_ADTS': 'is-adts',
    'AMEDIAFORMAT_KEY_IS_AUTOSELECT': 'is-autoselect',
    'AMEDIAFORMAT_KEY_IS_DEFAULT': 'is-default',
    'AMEDIAFORMAT_KEY_IS_FORCED_SUBTITLE': 'is-forced-subtitle',
    'AMEDIAFORMAT_KEY_I_FRAME_INTERVAL': 'i-frame-interval',
    'AMEDIAFORMAT_KEY_LANGUAGE': 'language',
    'AMEDIAFORMAT_KEY_LATENCY': 'latency',
    'AMEDIAFORMAT_KEY_LEVEL': 'level',
    'AMEDIAFORMAT_KEY_MAX_HEIGHT': 'max-height',
    'AMEDIAFORMAT_KEY_MAX_INPUT_SIZE': 'max-input-size',
    'AMEDIAFORMAT_KEY_MAX_WIDTH': 'max-width',
    'AMEDIAFORMAT_KEY_MIME': 'mime',
    'AMEDIAFORMAT_KEY_MPEG_USER_DATA': 'mpeg-user-data',
    'AMEDIAFORMAT_KEY_OPERATING_RATE': 'operating-rate',
    'AMEDIAFORMAT_KEY_PCM_ENCODING': 'pcm-encoding',
    'AMEDIAFORMAT_KEY_PRIORITY': 'priority',
    'AMEDIAFORMAT_KEY_PROFILE': 'profile',
    'AMEDIAFORMAT_KEY_PUSH_BLANK_BUFFERS_ON_STOP': 'push-blank-buffers-on-shutdown',
    'AMEDIAFORMAT_KEY_REPEAT_PREVIOUS_FRAME_AFTER': 'repeat-previous-frame-after',
    'AMEDIAFORMAT_KEY_ROTATION': 'rotation-degrees',
    'AMEDIAFORMAT_KEY_SAMPLE_RATE': 'sample-rate',
    'AMEDIAFORMAT_KEY_SEI': 'sei',
    'AMEDIAFORMAT_KEY_SLICE_HEIGHT': 'slice-height',
    'AMEDIAFORMAT_KEY_STRIDE': 'stride',
    'AMEDIAFORMAT_KEY_TEMPORAL_LAYERING': 'ts-schema',
    'AMEDIAFORMAT_KEY_TEMPORAL_LAYER_ID': 'temporal-layer-id',
    'AMEDIAFORMAT_KEY_TILE_HEIGHT': 'tile-height',
    'AMEDIAFORMAT_KEY_TILE_WIDTH': 'tile-width',
    'AMEDIAFORMAT_KEY_TIME_US': 'timeUs',
    'AMEDIAFORMAT_KEY_TRACK_ID': 'track-id',
    'AMEDIAFORMAT_KEY_TRACK_INDEX': 'track-index',
    'AMEDIAFORMAT_KEY_WIDTH': 'width',
}


def declarations():
    return ['#include <media/NdkMediaFormat.h>', '''
static int key_roundtrip(const char *const *slot, const char *literal) {
    const char *key = *slot;
    if (!key || strcmp(key, literal)) return 0;
    AMediaFormat *f = AMediaFormat_new();
    if (!f) return 0;
    int32_t a = 0, b = 0;
    AMediaFormat_setInt32(f, key, 41);
    int found = AMediaFormat_getInt32(f, literal, &a);
    AMediaFormat_setInt32(f, literal, -89);
    int ok = found && a == 41 && AMediaFormat_getInt32(f, key, &b) && b == -89;
    return AMediaFormat_delete(f) == AMEDIA_OK && ok;
}''']


def check(name, label, body):
    return ('AMediaFormat_' + name, label,
            'AMediaFormat *f = AMediaFormat_new(); if (f) { ' + body +
            ' if (AMediaFormat_delete(f) != AMEDIA_OK) ok = 0; }')


def checks():
    for key, value in KEYS.items():
        yield key, 'literal and two-way lookup', f'ok = key_roundtrip(&{key}, "{value}");'
    yield check('new', 'independent empty formats', '''
        AMediaFormat *g = AMediaFormat_new(); int32_t v = 7;
        AMediaFormat_setInt32(f, "same", 91);
        ok = g && g != f && !AMediaFormat_getInt32(g, "same", &v) && v == 7 &&
             AMediaFormat_getInt32(f, "same", &v) && v == 91;
        if (g) AMediaFormat_delete(g);''')
    yield check('new', 'case sensitive copied names', '''
        char name[] = "track"; int32_t v = 1;
        AMediaFormat_setInt32(f, name, -4); name[0] = 'T';
        ok = !AMediaFormat_getInt32(f, name, &v) && v == 1 &&
              AMediaFormat_getInt32(f, "track", &v) && v == -4;''')
    for kind, ctype, a, b, wrong in (
            ('Int32', 'int32_t', '-2147483647', '16384', 'Size'),
            ('Int64', 'int64_t', '-4294967297LL', '8589934591LL', 'Int32'),
            ('Float', 'float', '-0.125f', '0.75f', 'Double'),
            ('Double', 'double', '1.00000000023283064365386962890625', '-12.5', 'Float'),
            ('Size', 'size_t', '42000', '0', 'Int32')):
        get = f'AMediaFormat_get{kind}(f, "k", &v)'
        put = f'AMediaFormat_set{kind}'
        yield check('set' + kind, 'replace a different type', f'''
            {ctype} v = 8; const char *s = "keep";
            AMediaFormat_setString(f, "k", "old"); {put}(f, "k", {a});
            ok = {get} && v == {a} && !AMediaFormat_getString(f, "k", &s) && !strcmp(s, "keep");''')
        yield check('set' + kind, 'last write wins', f'''
            {ctype} v = 7; {put}(f, "k", {a}); {put}(f, "k", {b});
            ok = {get} && v == {b};''')
        yield check('get' + kind, 'absent key preserves output', f'{ctype} v = 9; ok = !{get} && v == 9;')
        yield check('get' + kind, 'type mismatch preserves output', f'''
            {ctype} v = 5; AMediaFormat_set{wrong}(f, "k", 23);
            ok = !{get} && v == 5;''')
        yield check('get' + kind, 'read twice with another key', f'''
            {ctype} v = 0; {put}(f, "k", {a}); {put}(f, "K", {b});
            ok = {get} && v == {a}; v = 0; ok = ok && {get} && v == {a};''')
    yield check('setRect', 'replace all four edges', '''
        int32_t l, t, r, b;
        AMediaFormat_setRect(f, "crop", 0, 0, 100, 100);
        AMediaFormat_setRect(f, "crop", -1, 2, 3, 44);
        ok = AMediaFormat_getRect(f, "crop", &l, &t, &r, &b) && l == -1 && t == 2 && r == 3 && b == 44;''')
    yield check('getRect', 'signed coordinates', '''
        int32_t l, t, r, b;
        AMediaFormat_setRect(f, "r", -72, -9, 4096, 0);
        ok = AMediaFormat_getRect(f, "r", &l, &t, &r, &b) && l == -72 && t == -9 && r == 4096 && b == 0;''')
    yield check('setString', 'copy mutable input', '''
        char data[] = "video/avc"; const char *s = NULL;
        AMediaFormat_setString(f, "mime", data); data[0] = 'V';
        ok = AMediaFormat_getString(f, "mime", &s) && s && !strcmp(s, "video/avc");''')
    yield check('setString', 'replace with empty value', '''
        const char *s = NULL; AMediaFormat_setInt32(f, "k", 0); AMediaFormat_setString(f, "k", "");
        ok = AMediaFormat_getString(f, "k", &s) && s && !*s;''')
    yield check('getString', 'snapshot across replacement and other reads', '''
        const char *s, *t, *u;
        AMediaFormat_setString(f, "k", "one"); AMediaFormat_setString(f, "j", "untouched");
        ok = AMediaFormat_getString(f, "k", &s);
        AMediaFormat_setString(f, "k", "two");
        ok = ok && AMediaFormat_getString(f, "j", &t) && !strcmp(t, "untouched") && !strcmp(s, "one") &&
             AMediaFormat_getString(f, "k", &u) && !strcmp(u, "two");''')
    yield check('setBuffer', 'embedded zero and mutable input', '''
        unsigned char data[] = {0, 255, 1, 0}; void *p = NULL; size_t n = 0;
        AMediaFormat_setBuffer(f, "k", data, sizeof(data)); data[1] = 42;
        ok = AMediaFormat_getBuffer(f, "k", &p, &n) && p && p != data && n == 4 &&
             !memcmp(p, "\\000\\377\\001\\000", 4);''')
    yield check('setBuffer', 'replace using slice of previous value', '''
        void *p = NULL; size_t n = 0;
        AMediaFormat_setBuffer(f, "k", "abcdef", 6);
        if (AMediaFormat_getBuffer(f, "k", &p, &n) && n == 6) {
            AMediaFormat_setBuffer(f, "k", (char *)p+1, 3);
            ok = AMediaFormat_getBuffer(f, "k", &p, &n) && n == 3 && !memcmp(p, "bcd", 3);
        }''')
    yield check('getBuffer', 'zero length is present', '''
        void *p = NULL; size_t n = 1; AMediaFormat_setBuffer(f, "k", "", 0);
        ok = AMediaFormat_getBuffer(f, "k", &p, &n) && p && !n;''')
    yield check('getBuffer', 'returned storage belongs to format', '''
        void *p = NULL, *q = NULL; size_t n = 0; AMediaFormat_setBuffer(f, "k", "abc", 3);
        if (AMediaFormat_getBuffer(f, "k", &p, &n) && n == 3) {
            ((char *)p)[2] = 'x';
            ok = AMediaFormat_getBuffer(f, "k", &q, &n) && n == 3 && p == q && !memcmp(q, "abx", 3);
        }''')
    for label, setup in [('missing', ''), ('wrong type', 'AMediaFormat_setInt32(f, "k", 8);')]:
        yield check('getBuffer', label + ' preserves both outputs', setup + '''
            void *p = f; size_t n = 87; ok = !AMediaFormat_getBuffer(f, "k", &p, &n) && p == f && n == 87;''')
        yield check('getString', label + ' preserves pointer', setup + '''
            const char *s = "sentinel", *saved = s; ok = !AMediaFormat_getString(f, "k", &s) && s == saved;''')
        yield check('getRect', label + ' preserves all edges', setup + '''
            int32_t l = 4, t = 3, r = 2, b = 1;
            ok = !AMediaFormat_getRect(f, "k", &l, &t, &r, &b) && l == 4 && t == 3 && r == 2 && b == 1;''')
    yield check('toString', 'empty', 'ok = !strcmp(AMediaFormat_toString(f), "}");')
    yield check('toString', 'stable snapshot and insertion order', '''
        AMediaFormat_setInt32(f, "z", 123); AMediaFormat_setString(f, "a", "opus");
        const char *s = AMediaFormat_toString(f); AMediaFormat_setSize(f, "z", 16);
        ok = !strcmp(s, "z: int32(123), a: string(opus)}") &&
             !strcmp(AMediaFormat_toString(f), "z: size_t(16), a: string(opus)}");''')
    yield check('toString', 'all eight types', r'''
        AMediaFormat_setInt32(f, "i", -42); AMediaFormat_setInt64(f, "l", -4294967297LL);
        AMediaFormat_setFloat(f, "float", -0.125f); AMediaFormat_setDouble(f, "d", 12.5);
        AMediaFormat_setSize(f, "size", 42000); AMediaFormat_setString(f, "tag", "a,b\"q");
        AMediaFormat_setBuffer(f, "bytes", "x", 1); AMediaFormat_setRect(f, "rect", -1, 2, 3, 44);
        ok = !strcmp(AMediaFormat_toString(f), "i: int32(-42), l: int64(-4294967297), float: float(-0.125000), "
            "d: double(12.500000), size: size_t(42000), tag: string(a,b\"q), bytes: data, rect: Rect(-1, 2, 3, 44)}");''')
