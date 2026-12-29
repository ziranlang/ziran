"""Check little-endian word recognition and its access boundaries."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'
# Functions that are not static keep a body of their own to look at.
SOURCE = '''
#include <stdint.h>
#define WORD(p,q) ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | \\
                   ((uint32_t)p[2] << 16) | ((uint32_t)q[3] << 24))
static uint32_t packed(const unsigned char *p) { return WORD(p,p); }
uint32_t observed(const volatile unsigned char *p) { return WORD(p,p); }
uint32_t split(const unsigned char *p, const unsigned char *q) { return WORD(p,q); }
uint32_t signed_bytes(const signed char *p) { return WORD(p,p); }
uint32_t swapped(const unsigned char *p) {
    return (uint32_t)p[1] | ((uint32_t)p[0] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
int main(void) {
    unsigned char data[] = {9,255,128,1,233};
    unsigned char *p = data + 1;
    return packed(p) != 0xe90180ffu || observed(p) != 0xe90180ffu ||
           split(p,data) != 0x010180ffu || swapped(p) != 0xe901ff80u ||
           signed_bytes((const signed char *)p) != 0xffffffffu;
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        source, image = Path(tmp) / 'word.c', Path(tmp) / 'word.zx'
        source.write_text(SOURCE)
        subprocess.run([HOST, 'build', source, '--target', 'zx', '-o', image], check=True, cwd=ROOT)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True, cwd=ROOT)
        subprocess.run([HOST, 'run', image], check=True, cwd=ROOT)
        graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
        loads = {fn['name']: [op['operands'][0] for block in fn['blocks']
                              for op in block['instructions'] if op['op'] == 'load']
                 for fn in graph['graph']['functions']}
        assert 'packed' not in loads and loads['__c_main'] == [4], loads
        for name in ('observed', 'split', 'signed_bytes', 'swapped'):
            assert len(loads[name]) == 4, loads
        print('PASS inlined unaligned word load, volatile, mixed bases, signed bytes and byte order')


if __name__ == '__main__':
    main()
