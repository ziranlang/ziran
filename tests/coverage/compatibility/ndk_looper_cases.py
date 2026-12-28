"""Exercise readiness, event dispatch and callback mutation in one real looper."""


def declarations():
    yield '#include <android/looper.h>'
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '''
#ifdef __ANDROID__
/* The current header hides this legacy export, still present on API 28. */
extern int legacy_poll_all(int, int *, int *, void **) __asm__("ALooper_pollAll");
#define ALooper_pollAll legacy_poll_all
#endif
static ALooper *loop;
static int tag;
struct response { int fd, hits, events, keep, replace, byte; };
static int consume(int fd, int events, void *data) {
    struct response *r = data;
    char ch;
    if (fd != r->fd || read(fd, &ch, 1) != 1) abort();
    r->hits++;
    r->events = events;
    r->byte = ch;
    if (r->replace && ALooper_addFd(loop, fd, 75, ALOOPER_EVENT_INPUT, NULL, &tag) != 1) abort();
    return r->keep;
}
static int idle(int expected, int timeout) {
    int fd = -7, events = -1;
    void *data = &tag;
    int rc = ALooper_pollOnce(timeout, &fd, &events, &data);
    return rc == expected && fd == 0 && events == 0 && data == NULL;
}'''


PIPE = '''
    int p[2], fd = -1, events = -1;
    void *data = NULL;
    if (pipe2(p, O_NONBLOCK | O_CLOEXEC)) return 41;'''
END = '''
    if (close(p[0]) || close(p[1])) return 42;'''


def checks():
    yield 'ALooper_forThread', 'initially absent', 'ok = ALooper_forThread() == NULL;'
    yield 'ALooper_prepare', 'bind to calling thread', '''
        loop = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
        ok = loop != NULL && ALooper_forThread() == loop;'''
    yield 'ALooper_prepare', 'repeat preserves pending wake', '''
        ALooper_wake(loop);
        ok = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS) == loop && idle(ALOOPER_POLL_WAKE, 0);'''
    for wakes in (1, 2, 9):
        yield 'ALooper_wake', f'coalesce {wakes} and consume once', f'''
            for (int i = 0; i < {wakes}; i++) ALooper_wake(loop);
            ok = idle(ALOOPER_POLL_WAKE, 10) && idle(ALOOPER_POLL_TIMEOUT, 0);'''
    yield 'ALooper_addFd', 'reject invalid descriptor', '''
        ok = ALooper_addFd(loop, -1, 5, ALOOPER_EVENT_INPUT, NULL, &tag) == -1;'''
    yield 'ALooper_addFd', 'negative non-callback ID rejected', PIPE + '''
        ok = ALooper_addFd(loop, p[0], -2, ALOOPER_EVENT_INPUT, NULL, NULL) == -1 &&
            ALooper_removeFd(loop, p[0]) == 0;''' + END
    yield 'ALooper_addFd', 'replacement updates ID and data without duplicate delivery', PIPE + '''
        if (ALooper_addFd(loop, p[0], 3, ALOOPER_EVENT_INPUT, NULL, NULL) != 1) return 43;
        ok = ALooper_addFd(loop, p[0], 7, ALOOPER_EVENT_INPUT, NULL, &tag) == 1 &&
            write(p[1], "x", 1) == 1 && ALooper_pollOnce(0, &fd, &events, &data) == 7 &&
            fd == p[0] && events == ALOOPER_EVENT_INPUT && data == &tag;
        if (ALooper_removeFd(loop, p[0]) != 1) return 44;
        ok = ok && idle(ALOOPER_POLL_TIMEOUT, 0);''' + END
    yield 'ALooper_removeFd', 'absent, remove ready descriptor, then remove again', PIPE + '''
        ok = !ALooper_removeFd(loop, p[0]) &&
            ALooper_addFd(loop, p[0], 6, ALOOPER_EVENT_INPUT, NULL, NULL) == 1 &&
            write(p[1], "r", 1) == 1 && ALooper_removeFd(loop, p[0]) == 1 &&
            !ALooper_removeFd(loop, p[0]) && idle(ALOOPER_POLL_TIMEOUT, 0);
        char ch;
        ok = ok && read(p[0], &ch, 1) == 1 && ch == 'r';''' + END
    for ms in (0, 2):
        yield 'ALooper_pollOnce', f'idle clears output fields at {ms} ms', f'ok = idle(ALOOPER_POLL_TIMEOUT, {ms});'
    for name in ('ALooper_pollOnce', 'ALooper_pollAll'):
        for index, event in enumerate(('INPUT', 'OUTPUT')):
            yield name, 'level readiness ' + event, PIPE + f'''
                if (ALooper_addFd(loop, p[{index}], 0, ALOOPER_EVENT_{event}, NULL, &tag) != 1) return 45;
                if (write(p[1], "v", 1) != 1) return 46;
                ok = {name}(10, &fd, &events, &data) == 0 && fd == p[{index}] &&
                    events == ALOOPER_EVENT_{event} && data == &tag && {name}(0, NULL, NULL, NULL) == 0;
                if (ALooper_removeFd(loop, p[{index}]) != 1) return 47;''' + END
        yield name, 'hangup without readable bytes', PIPE + f'''
            if (ALooper_addFd(loop, p[0], 17, ALOOPER_EVENT_INPUT, NULL, NULL) != 1 || close(p[1])) return 48;
            ok = {name}(10, &fd, &events, &data) == 17 && fd == p[0] &&
                events == ALOOPER_EVENT_HANGUP && data == NULL;
            if (ALooper_removeFd(loop, p[0]) != 1 || close(p[0])) return 49;'''
        for keep in (0, 1):
            expected = 'ALOOPER_POLL_CALLBACK' if name == 'ALooper_pollOnce' else 'ALOOPER_POLL_TIMEOUT'
            yield name, f'callback reads data and returns {keep}', PIPE + f'''
                struct response r = {{p[0], 0, 0, {keep}, 0, 0}};
                if (ALooper_addFd(loop, p[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, consume, &r) != 1 ||
                    write(p[1], "c", 1) != 1) return 50;
                ok = {name}(0, &fd, &events, &data) == {expected} && !fd && !events && !data &&
                    r.hits == 1 && r.events == ALOOPER_EVENT_INPUT && r.byte == 'c' &&
                    ALooper_removeFd(loop, p[0]) == {keep};''' + END
    yield 'ALooper_pollOnce', 'callback replacement survives zero return', PIPE + '''
        struct response r = {p[0], 0, 0, 0, 1, 0};
        if (ALooper_addFd(loop, p[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, consume, &r) != 1 ||
            write(p[1], "ab", 2) != 2) return 51;
        ok = idle(ALOOPER_POLL_CALLBACK, 0) && r.hits == 1 && r.byte == 'a' &&
            ALooper_pollOnce(0, &fd, &events, &data) == 75 && fd == p[0] &&
            events == ALOOPER_EVENT_INPUT && data == &tag && ALooper_removeFd(loop, p[0]) == 1;''' + END
    yield 'ALooper_pollAll', 'repeat until all callback input consumed', PIPE + '''
        struct response r = {p[0], 0, 0, 1, 0, 0};
        if (ALooper_addFd(loop, p[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, consume, &r) != 1 ||
            write(p[1], "xyz", 3) != 3) return 52;
        ok = ALooper_pollAll(0, &fd, &events, &data) == ALOOPER_POLL_TIMEOUT &&
            r.hits == 3 && r.byte == 'z' && ALooper_removeFd(loop, p[0]) == 1;''' + END
