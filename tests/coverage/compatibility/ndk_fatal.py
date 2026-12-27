"""Each fatal API gets its own executable so exit and cleanup are observable."""


class Fatal:
    def __init__(self, name):
        if name not in ('err', 'errx', 'verr', 'verrx'):
            raise ValueError(name)
        self.name = name

    def groups(self):
        return {self.name: ['format arguments and errno suffix', 'exit with status zero after running cleanup']}

    def program(self):
        declaration = ''
        call = self.name
        if call.startswith('v'):
            declaration = f'''static void forward(int status, const char *format, ...) {{
    va_list args;
    va_start(args,format);
    {call}(status,format,args);
    va_end(args);
}}
'''
            call = 'forward'
        return r'''#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <err.h>
#include <stdarg.h>

static void done(void) {
    char text[128];
    if (fflush(stderr)) _Exit(80);
    rewind(stderr);
    size_t n=fread(text,1,sizeof text,stderr);
    if (!feof(stderr) || ferror(stderr) || fwrite(text,1,n,stdout)!=n) _Exit(81);
    puts("cleanup");
}
''' + declaration + f'''int main(void) {{
    if (freopen("failure","w+b",stderr)!=stderr || remove("failure") || atexit(done)) return 82;
    setprogname("/bin/process");
    errno=EACCES;
    {call}(0,"file=%s code=%04d","config",17);
    return 83;
}}
'''

    def parse(self, text):
        reason = '' if self.name.endswith('x') else ': Permission denied'
        if text != f'process: file=config code=0017{reason}\ncleanup\n':
            raise ValueError(f'Unexpected {self.name} output: {text!r}')
        return {self.name: [1, 1]}
