"""Observe Bionic's public, null-terminated environment vector."""


def declarations():
    yield '#include <unistd.h>'
    yield 'extern char **environ;'
    yield '''
    static int single_entry(const char *assignment) {
        return environ && environ[0] && !environ[1] && !strcmp(environ[0], assignment);
    }'''


def checks():
    yield 'environ', 'inherited assignment shares its value with getenv', '''
        char *value = getenv("ZIRAN_NDK_TEST");
        int matches = 0;
        for (char **p = environ; p && *p; ++p) {
            if (!strncmp(*p, "ZIRAN_NDK_TEST=", sizeof "ZIRAN_NDK_TEST=" - 1)) {
                ++matches;
                ok = value == *p + sizeof "ZIRAN_NDK_TEST=" - 1 && !strcmp(value, "api35");
            }
        }
        ok = ok && matches == 1 && !getenv("ZIRAN_NDK_ABSENT");'''
    yield 'environ', 'clear and repopulate a terminated vector', '''
        ok = !clearenv() && (!environ || !environ[0]) && !setenv("ZXA", "", 1) && single_entry("ZXA=");'''
    yield 'environ', 'replace owned storage without duplicating a key', '''
        char value[] = "red";
        if (clearenv() || setenv("ZXA", value, 1)) abort();
        value[0] = 'b';
        ok = single_entry("ZXA=red") && !setenv("ZXA", "one=two", 1) && single_entry("ZXA=one=two") &&
             getenv("ZXA") == environ[0] + 4;'''
    yield 'environ', 'borrow caller storage and observe both edits', '''
        static char entry[] = "ZXA=cat";
        if (clearenv() || putenv(entry)) abort();
        ok = single_entry("ZXA=cat") && environ[0] == entry;
        entry[2] = 'B';
        entry[4] = 'b';
        ok = ok && single_entry("ZXB=bat") && !getenv("ZXA") && getenv("ZXB") == entry + 4;'''
    yield 'environ', 'remove only the shorter name and retain terminator', '''
        if (clearenv() || setenv("ZXA", "1", 1) || setenv("ZXAB", "2", 1)) abort();
        ok = environ && environ[0] && environ[1] && !environ[2] &&
             !unsetenv("ZXA") && single_entry("ZXAB=2") && !unsetenv("ZXAB") &&
             (!environ || !environ[0]);'''
    yield 'environ', 'overwrite preserves order and other pointers', '''
        static char first[] = "ZXA=first", last[] = "ZXC=last";
        if (clearenv() || putenv(first) || setenv("ZXB", "middle", 1) || putenv(last)) abort();
        ok = !setenv("ZXB", "new", 1) && environ && environ[0] == first &&
             environ[1] && !strcmp(environ[1], "ZXB=new") && environ[2] == last && !environ[3] &&
             !unsetenv("ZXB") && environ[0] == first && environ[1] == last && !environ[2];'''
    yield 'environ', 'no overwrite retains borrowed storage and empty value', '''
        static char item[] = "ZXA=";
        if (clearenv() || putenv(item)) abort();
        ok = !setenv("ZXA", "ignored", 0) && single_entry("ZXA=") && environ[0] == item &&
             getenv("ZXA") == item + 4;'''
    yield 'environ', 'renamed borrowed keys can collide and unset removes every match', '''
        static char a[] = "ZXA=1", b[] = "ZXB=2";
        if (clearenv() || putenv(a) || putenv(b) || setenv("ZXC", "3", 1)) abort();
        b[2] = 'A';
        ok = getenv("ZXA") == a + 4 && !getenv("ZXB") && !unsetenv("ZXA") && single_entry("ZXC=3");'''
    yield 'environ', 'grow the vector and keep borrowed assignments live', '''
        static char first[] = "ZXA=one";
        char name[32];
        char ***vector = &environ;
        if (clearenv() || putenv(first)) abort();
        for (int i = 0; i < 80; ++i) {
            snprintf(name, sizeof name, "ZX_%d", i);
            if (setenv(name, name, 1)) abort();
        }
        first[4] = 'O';
        int count = 0;
        while (environ && count < 82 && environ[count]) ++count;
        ok = vector == &environ && *vector == environ && count == 81 && environ[0] == first && getenv("ZXA") == first + 4 &&
             !strcmp(getenv("ZXA"), "One") && !strcmp(environ[80], "ZX_79=ZX_79") &&
             !clearenv() && (!environ || !environ[0]) && !getenv("ZX_79");'''
    yield 'environ', 'caller replaces the environment vector', """
        static char item[] = "ZXA=one";
        static char *replacement[] = {item, NULL};
        if (clearenv() || setenv("OLD", "old", 1)) abort();
        environ = replacement;
        ok = !getenv("OLD") && getenv("ZXA") == item + 4 && !setenv("ZXB", "two", 1) &&
             environ[0] == item && !strcmp(environ[1], "ZXB=two") && !environ[2] &&
             !unsetenv("ZXA") && single_entry("ZXB=two") && !clearenv();"""
