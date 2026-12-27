"""Compare complete service enumeration and numeric-host resolution without DNS."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
from ndk_children import observe
import ndk_targets as targets


PROGRAM = r'''#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <netdb.h>

int main(void) {
    setservent(1);
    struct servent *s;
    int count = 0;
    while ((s = getservent())) {
        if (++count > 545) return 1;
        printf("%d %s %s", ntohs(s->s_port), s->s_name, s->s_proto);
        if (s->s_aliases) {
            for (char **a = s->s_aliases; *a; a++) printf(" %s", *a);
        }
        char name[64], proto[16];
        strcpy(name, s->s_name);
        strcpy(proto, s->s_proto);
        int port = s->s_port;
        s = getservbyname(name, proto);
        if (!s) return 2;
        printf(" name=%d", ntohs(s->s_port));
        s = getservbyport(port, proto);
        if (!s) return 3;
        printf(" port=%s\n", s->s_name);
    }
    endservent();
    const char *services[] = {"http", "domain", "ftp", "fsp", "www", "missing", "ssh", "smtp"};
    int types[] = {0, SOCK_STREAM, SOCK_DGRAM};
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 3; j++) {
            struct addrinfo hints = {0}, *list = NULL;
            hints.ai_flags = AI_NUMERICHOST;
            hints.ai_socktype = types[j];
            int error = getaddrinfo("192.0.2.1", services[i], &hints, &list);
            printf("%s %d %d", services[i], types[j], error);
            if (!error) {
                for (struct addrinfo *a = list; a; a = a->ai_next) {
                    struct sockaddr_in *v4 = (struct sockaddr_in *)a->ai_addr;
                    printf(" %d/%d/%d", a->ai_socktype, a->ai_protocol, ntohs(v4->sin_port));
                }
                freeaddrinfo(list);
            }
            puts("");
        }
    }
    int ports[] = {21, 22, 53, 80, 443, 65333};
    for (int i = 0; i < 6; i++) {
        struct sockaddr_in addr = {0};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(ports[i]);
        for (int j = 0; j < 2; j++) {
            for (int len = 4; len <= 16; len += 12) {
                char name[16] = "kept";
                int flags = NI_NUMERICHOST | (j ? NI_DGRAM : 0);
                int e = getnameinfo((struct sockaddr *)&addr, sizeof addr, NULL, 0, name, len, flags);
                printf("%d %d %d %d %s\n", ports[i], j, len, e, name);
            }
        }
    }
    return 0;
}
'''


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    calls = {'getservbyname', 'getservbyport', 'getservent', 'setservent', 'endservent',
             'getaddrinfo', 'freeaddrinfo', 'getnameinfo'}
    with tempfile.TemporaryDirectory(prefix='ndk-services-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        source.write_text(PROGRAM)
        commands = {}
        for abi in targets.HOST:
            behavior.reference_inputs(tools, None, abi)
            commands[abi] = [targets.build(tools, abi, source, calls)]
        image = root / 'calls.zx'
        native = root / 'calls'
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        commands.update(zx=[behavior.RUNNER, image], native=[native])
        outputs = [subprocess.check_output(cmd, cwd=root, timeout=20).splitlines() for cmd in commands.values()]
        if len(outputs[0]) != 545 + 48 or not outputs[0][544].startswith(b'60179 fido tcp '):
            raise ValueError('Unexpected Android service table boundary')
        for index, rows in enumerate(zip(*outputs, strict=True)):
            if len(set(rows)) != 1:
                raise ValueError(f'Service result {index} differs: {dict(zip(commands, rows))}')
        print('545 service records and 48 resolution cases matched both x86 Bionic targets, ZX and native')


if __name__ == '__main__':
    observe(main)
