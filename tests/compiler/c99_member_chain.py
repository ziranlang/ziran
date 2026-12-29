"""Inline ordinary C pointer chains but preserve volatile and bit-field reads."""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'
SOURCE = '''
struct leaf { int value; volatile int observed; unsigned bits : 3; };
struct node { struct leaf *data; struct leaf *volatile link; };
struct root { struct node *child; volatile struct node *watched; };
static int read_chain(struct root *r) { return r->child->data->value; }
static int guarded(struct root *r) { return r && r->child && r->child->data->value; }
static int observed(struct root *r) { return r->child->data->observed; }
static int link_read(struct root *r) { return r->child->link->value; }
static int watched(struct root *r) { return r->watched->data->value; }
static int bits(struct root *r) { return r->child->data->bits; }
int main(void) {
    struct leaf f = {17, 31, 5};
    struct node n = {&f, &f};
    struct root r = {&n, &n}, empty = {0, 0};
    struct root *p = &r;
    return read_chain(p++) != 17 || p != &r + 1 || guarded(0) || guarded(&empty) ||
           !guarded(&r) || observed(&r) != 31 || link_read(&r) != 17 ||
           watched(&r) != 17 || bits(&r) != 5;
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        source, image = Path(tmp) / 'chain.c', Path(tmp) / 'chain.zx'
        source.write_text(SOURCE)
        subprocess.run([HOST, 'build', source, '--target', 'zx', '-o', image], check=True, cwd=ROOT)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True, cwd=ROOT)
        subprocess.run([HOST, 'run', image], check=True, cwd=ROOT)
        graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
        names = {fn['name'] for fn in graph['graph']['functions']}
        assert not names.intersection({'read_chain', 'guarded'}), names
        assert {'observed', 'link_read', 'watched', 'bits'} <= names, names
        print('PASS nested reads, single argument evaluation, short circuit, volatile and bit-fields')


if __name__ == '__main__':
    main()
