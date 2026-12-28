"""Check actual unwind addresses without pinning a process's load addresses."""


def declarations():
    yield '#include <execinfo.h>'
    yield '#include <unistd.h>'
    yield r'''
    static __attribute__((noinline)) int capture(void **frames, int limit, int depth) {
        if (!depth) return backtrace(frames, limit);
        /* Keep each recursive frame alive across the call. */
        volatile int count = capture(frames, limit, depth - 1);
        return count;
    }
    static int bounded(int limit) {
        void *slots[18];
        for (int i = 0; i < 18; ++i) slots[i] = &slots[i];
        int n = capture(slots + 1, limit, 5);
        if (n != limit || slots[0] != &slots[0]) return 0;
        for (int i = 1; i <= n; ++i)
            if (!slots[i] || slots[i] == &slots[i]) return 0;
        for (int i = n + 1; i < 18; ++i)
            if (slots[i] != &slots[i]) return 0;
        return 1;
    }
    static int growth(int depth) {
        void *shorter[32], *longer[32];
        int a = capture(shorter, 32, 1);
        int b = capture(longer, 32, depth + 1);
        if (a < 2 || b != a + depth || b >= 32) return 0;
        for (int i = 0; i < b; ++i) if (!longer[i]) return 0;
        return 1;
    }
    static int rendered(int count, int descriptor) {
        void *stack[16], *order[4];
        if (capture(stack, 16, 2) < 3 || stack[0] == stack[1]) return 0;
        order[0] = stack[1]; order[1] = stack[0];
        order[2] = stack[1]; order[3] = stack[2];
        char lines[4][64];
        for (int i = 0; i < count; ++i)
            snprintf(lines[i], sizeof(lines[i]), "[%p]", order[i]);
        if (!descriptor) {
            char **symbols = backtrace_symbols(order, count);
            if (!symbols) return 0;
            int good = 1;
            for (int i = 0; i < count; ++i)
                if (!symbols[i] || strcmp(symbols[i], lines[i])) good = 0;
            free(symbols);
            return good;
        }
        int fds[2];
        if (pipe(fds)) abort();
        backtrace_symbols_fd(order, count, fds[1]);
        /* The caller still owns the descriptor after the final newline. */
        if (write(fds[1], "!", 1) != 1 || close(fds[1])) abort();
        FILE *input = fdopen(fds[0], "r");
        if (!input) abort();
        int good = 1;
        for (int i = 0; i < count; ++i) {
            char line[80];
            if (!fgets(line, sizeof(line), input) || strcmp(line, strcat(lines[i], "\n"))) good = 0;
        }
        if (fgetc(input) != '!' || fgetc(input) != EOF || !feof(input)) good = 0;
        if (fclose(input)) abort();
        return good;
    }'''


def checks():
    for limit in (1, 2, 5):
        yield 'backtrace', f'truncate at {limit} without overwriting adjacent slots', f'ok = bounded({limit});'
    for depth in (1, 7):
        yield 'backtrace', f'unwind {depth} additional live frames', f'ok = growth({depth});'
    for descriptor, name in enumerate(('backtrace_symbols', 'backtrace_symbols_fd')):
        for count, label in enumerate(('one address', 'reversed pair', 'repeated address', 'four entries'), 1):
            yield name, label, f'ok = rendered({count}, {descriptor});'
