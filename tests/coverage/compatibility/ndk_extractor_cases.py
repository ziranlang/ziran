"""Extract PCM bytes from a bounded RIFF file through the NDK media API."""

from struct import pack


# 16-bit mono at 8000 Hz, one full 32 KiB Android 9 WAV packet plus 37 frames.
FRAMES = 16384 + 37
RATE = 8000


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <media/NdkMediaExtractor.h>'
    header = pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + 2*FRAMES, b'WAVE', b'fmt ', 16,
                  1, 1, RATE, 2*RATE, 2, 16, b'data', 2*FRAMES)
    yield 'static const uint8_t riff[] = {' + ','.join(map(str, header)) + '};'
    yield f'enum {{ PCM_SIZE = {2*FRAMES}, FIRST = 32768, PREFIX = 17 }};'
    yield '''
static uint8_t pcm[PCM_SIZE], packet[PCM_SIZE + 2];
static int wave_fd(void) {
    const char *name = "sample-window.wav";
    int fd = open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0 || unlink(name)) abort();
    if (!pcm[0]) {
        for (int i = 0; i < PCM_SIZE; ++i) pcm[i] = (uint8_t)(37 + 19*i + i/251);
    }
    if (write(fd, pcm, PREFIX) != PREFIX || write(fd, riff, sizeof riff) != sizeof riff ||
        write(fd, pcm, PCM_SIZE) != PCM_SIZE || write(fd, pcm, 31) != 31) abort();
    return fd;
}
static AMediaExtractor *wave_source(int selected) {
    AMediaExtractor *e = AMediaExtractor_new();
    int fd = wave_fd();
    if (!e || AMediaExtractor_setDataSourceFd(e, fd, PREFIX, sizeof riff + PCM_SIZE) != AMEDIA_OK ||
        close(fd)) abort();
    if (selected && AMediaExtractor_selectTrack(e, 0) != AMEDIA_OK) abort();
    return e;
}
static int sample_matches(AMediaExtractor *e, size_t offset, size_t bytes) {
    packet[0] = 197;
    packet[bytes + 1] = 201;
    ssize_t count = AMediaExtractor_readSampleData(e, packet + 1, bytes);
    return count == (ssize_t)bytes && !memcmp(packet + 1, pcm + offset, bytes) &&
           packet[0] == 197 && packet[bytes + 1] == 201;
}'''


def check(name, label, body, init='wave_source(1)'):
    return 'AMediaExtractor_' + name, label, f'''
        AMediaExtractor *e = {init};
        if (!e) return 71;
        {body}
        if (AMediaExtractor_delete(e) != AMEDIA_OK) return 72;'''


def checks():
    empty = 'AMediaExtractor_new()'
    ready = 'wave_source(0)'
    yield check('new', 'independent selection and cursor state', '''
        AMediaExtractor *second = wave_source(1);
        ok = e != second && AMediaExtractor_advance(e) && AMediaExtractor_getSampleTime(e) == 2048000 &&
             AMediaExtractor_getSampleTime(second) == 0 && sample_matches(second, 0, FIRST);
        if (AMediaExtractor_delete(second) != AMEDIA_OK) return 73;''')
    yield check('setDataSourceFd', 'offset source survives descriptor close', '''
        int fd = wave_fd();
        media_status_t result = AMediaExtractor_setDataSourceFd(e, fd, PREFIX, sizeof riff + PCM_SIZE);
        if (close(fd)) return 74;
        ok = result == AMEDIA_OK && AMediaExtractor_selectTrack(e, 0) == AMEDIA_OK &&
             sample_matches(e, 0, FIRST);''', empty)
    yield check('setDataSourceFd', 'short slice excludes valid PCM outside it', '''
        int fd = wave_fd();
        ok = AMediaExtractor_setDataSourceFd(e, fd, PREFIX, 8) != AMEDIA_OK &&
             !AMediaExtractor_getTrackCount(e);
        if (close(fd)) return 75;''', empty)
    yield check('getTrackCount', 'before opening', 'ok = AMediaExtractor_getTrackCount(e) == 0;', empty)
    yield check('getTrackCount', 'one track independent of selection', '''
        ok = AMediaExtractor_getTrackCount(e) == 1 && AMediaExtractor_unselectTrack(e, 0) == AMEDIA_OK &&
             AMediaExtractor_getTrackCount(e) == 1;''')
    yield check('getFileFormat', 'WAV container MIME', '''
        AMediaFormat *f = AMediaExtractor_getFileFormat(e);
        const char *mime = NULL;
        ok = f && AMediaFormat_getString(f, "mime", &mime) && !strcmp(mime, "audio/x-wav");
        if (f) AMediaFormat_delete(f);''', ready)
    yield check('getTrackFormat', 'raw samples and exact duration', '''
        AMediaFormat *f = AMediaExtractor_getTrackFormat(e, 0);
        const char *mime = NULL;
        int32_t rate = 0, channels = 0;
        int64_t duration = 0;
        ok = f && AMediaFormat_getString(f, "mime", &mime) && !strcmp(mime, "audio/raw") &&
             AMediaFormat_getInt32(f, "sample-rate", &rate) && rate == 8000 &&
             AMediaFormat_getInt32(f, "channel-count", &channels) && channels == 1 &&
             AMediaFormat_getInt64(f, "durationUs", &duration) && duration == 2052625;
        if (f) AMediaFormat_delete(f);''', ready)
    yield check('selectTrack', 'first selection exposes PCM', '''
        ok = AMediaExtractor_getSampleTime(e) == -1 && AMediaExtractor_selectTrack(e, 0) == AMEDIA_OK &&
             sample_matches(e, 0, FIRST);''', ready)
    yield check('selectTrack', 'duplicate selection preserves position', '''
        ok = AMediaExtractor_advance(e) && AMediaExtractor_selectTrack(e, 0) == AMEDIA_OK &&
             AMediaExtractor_getSampleTime(e) == 2048000;''')
    yield check('unselectTrack', 'last selection removed twice then restored', '''
        ok = AMediaExtractor_unselectTrack(e, 0) == AMEDIA_OK && AMediaExtractor_getSampleTime(e) == -1 &&
             AMediaExtractor_unselectTrack(e, 0) == AMEDIA_OK && AMediaExtractor_selectTrack(e, 0) == AMEDIA_OK &&
             sample_matches(e, 0, FIRST);''')
    for name in ('selectTrack', 'unselectTrack'):
        yield check(name, 'bad index leaves valid selection intact', f'''
            ok = AMediaExtractor_{name}(e, 1) != AMEDIA_OK && AMediaExtractor_getSampleTrackIndex(e) == 0;''')
    yield check('readSampleData', 'two guarded reads without advancing', '''
        ok = sample_matches(e, 0, FIRST) && sample_matches(e, 0, FIRST);''')
    yield check('readSampleData', 'short buffer rejected without consuming data', '''
        packet[0] = 117;
        ok = AMediaExtractor_readSampleData(e, packet, FIRST - 1) == -1 && packet[0] == 117 &&
             sample_matches(e, 0, FIRST);''')
    yield check('readSampleData', 'final packet excludes trailing bytes', '''
        ok = AMediaExtractor_advance(e) && sample_matches(e, FIRST, PCM_SIZE - FIRST);''')
    for name, first, last, absent in [
            ('getSampleTime', '0', '2048000', '-1'), ('getSampleTrackIndex', '0', '0', '-1'),
            ('getSampleSize', 'FIRST', 'PCM_SIZE - FIRST', '-1'),
            ('getSampleFlags', 'AMEDIAEXTRACTOR_SAMPLE_FLAG_SYNC', 'AMEDIAEXTRACTOR_SAMPLE_FLAG_SYNC', 'UINT32_MAX')]:
        read = f'AMediaExtractor_{name}(e)'
        yield check(name, 'unselected', f'ok = {read} == {absent};', ready)
        yield check(name, 'first and last packets then end', f'''
            ok = {read} == {first} && AMediaExtractor_advance(e) && {read} == {last} &&
                 AMediaExtractor_advance(e) && {read} == {absent};''')
    yield check('advance', 'consume both packets and remain at end', '''
        ok = AMediaExtractor_advance(e) && sample_matches(e, FIRST, PCM_SIZE - FIRST) &&
             AMediaExtractor_advance(e) && !AMediaExtractor_advance(e) && !AMediaExtractor_advance(e) &&
             AMediaExtractor_readSampleData(e, packet, sizeof packet) == -1;''')
    yield check('advance', 'no selection', 'ok = !AMediaExtractor_advance(e);', ready)
    for mode in ('PREVIOUS_SYNC', 'NEXT_SYNC', 'CLOSEST_SYNC'):
        yield check('seekTo', mode + ' aligned PCM then rewind', f'''
            ok = AMediaExtractor_seekTo(e, 2000000, AMEDIAEXTRACTOR_SEEK_{mode}) == AMEDIA_OK &&
                 AMediaExtractor_getSampleTime(e) == 2000000 && sample_matches(e, 32000, PCM_SIZE - 32000) &&
                 AMediaExtractor_seekTo(e, 0, AMEDIAEXTRACTOR_SEEK_{mode}) == AMEDIA_OK &&
                 AMediaExtractor_getSampleTime(e) == 0 && sample_matches(e, 0, FIRST);''')
    for bits in (8, 16, 24, 32):
        # Eight interleaved stereo frames, including both signs and zero.
        levels = [-128, 127, -63, 0, 1, 75, -101, 42] * 2
        width = bits // 8
        data = (bytes(x + 128 for x in levels) if bits == 8 else b''.join(
            (x << (bits - 8)).to_bytes(width, 'little', signed=True) for x in levels))
        if bits == 24:
            # Nonzero low bytes distinguish packed samples from re-expanded 16-bit PCM.
            data = b''.join(bytes([i + 1]) + data[i*3+1:i*3+3] for i in range(len(levels)))
        want = data if bits == 24 else b''.join(pack('<h', x * 256) for x in levels)
        label = '24-bit stereo retains packed bytes' if bits == 24 else f'{bits}-bit stereo to signed 16-bit'
        header = pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(data), b'WAVE', b'fmt ', 16,
                      1, 2, 16000, 32000*width, 2*width, bits, b'data', len(data))
        yield check('readSampleData', label, f'''
            const uint8_t file[] = {{{','.join(map(str, header + data))}}};
            const uint8_t expected[] = {{{','.join(map(str, want))}}};
            int fd = open("stereo.wav", O_CREAT | O_EXCL | O_RDWR, 0600);
            if (fd < 0 || unlink("stereo.wav") || write(fd, file, sizeof file) != sizeof file) return 76;
            ok = AMediaExtractor_setDataSourceFd(e, fd, 0, sizeof file) == AMEDIA_OK &&
                 AMediaExtractor_selectTrack(e, 0) == AMEDIA_OK &&
                 AMediaExtractor_getSampleSize(e) == sizeof expected &&
                 AMediaExtractor_readSampleData(e, packet, sizeof packet) == sizeof expected &&
                 !memcmp(packet, expected, sizeof expected);
            if (close(fd)) return 77;''', empty)
