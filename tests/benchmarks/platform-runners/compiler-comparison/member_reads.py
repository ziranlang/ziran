"""Compare the execution of ZX programs emitted by three C compiler builds."""
import argparse
import json
import os
from pathlib import Path
import statistics
import tempfile

from compare import HOST, READER, ROOT, command, digest, timed


CASES = {
    'read': ('n->field->value', 19000000),
    'guard': ('n && n->field && n->field->value', 1000000),
    'compare': ('n->field->value == 13', 500000),
    'type': ('n->kind == 3 || (n->kind == 2 && n->field->value == 13)', 500000),
}


def source(name):
    expression, total = CASES[name]
    tag = 'int kind; ' if name == 'type' else ''
    prefix = '2,' if name == 'type' else ''
    return f'''struct Field {{ int value; }};
struct Node {{ {tag}struct Field *field; }};
static int read_node(const struct Node *n) {{ return {expression}; }}
int main(void) {{
 struct Field a={{13}}, b={{25}}; struct Node nodes[2]={{{{{prefix}&a}},{{{prefix}&b}}}};
 unsigned sum=0;
 for (int i=0;i<1000000;i++) sum+=read_node(&nodes[i&1]);
 return sum!={total};
}}
'''


def measure(work, host, guests, data):
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(work),
               ZIRAN_HOT_CODE='0', ZIRAN_COMPILER_PROFILE='0')
    for name in CASES:
        src = work / 'read.c'
        src.write_text(source(name))
        images = {}
        stats = {}
        for label, guest in guests.items():
            image = work / f'{name}-{label}.zx'
            cmd = command('Ziran ZX' if guest else 'Ziran', src, image, guest)
            cmd[0] = host
            timed(cmd, env)
            timed([READER, image], env)
            timed([host, 'run', image], env)
            images[label] = image
            stats[label] = dict(sha256=digest(image), size=image.stat().st_size)
        keep = 'prior' if name in ('read', 'guard') else 'broad'
        if images['prior'].read_bytes() == images['broad'].read_bytes():
            raise RuntimeError(f'{name} did not exercise the code change')
        for label in ('selected', 'native'):
            if images[label].read_bytes() != images[keep].read_bytes():
                raise RuntimeError(f'{name} unexpectedly changed with {label}')
        # Time the two distinct programs. The selected output is identical to one.
        rows = {'prior': [], 'broad': []}
        for i in range(12):
            for label in (reversed(rows) if i % 2 else rows):
                row, _ = timed([host, 'run', images[label]], env)
                rows[label].append(row)
        data['cases'][name] = dict(source=digest(src), images=stats, selected=keep, results=rows)
        print(name, keep, {k: statistics.median(x['ms'] for x in r) for k, r in rows.items()}, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('prior', 'broad', 'selected', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    guests = dict(prior=args.prior.resolve(), broad=args.broad.resolve(),
                  selected=args.selected.resolve(), native=None)
    with tempfile.TemporaryDirectory() as tmp, HOST.open('rb') as fp:
        host = Path(f'/proc/{os.getpid()}/fd/{fp.fileno()}')
        files = dict(guests, native=host, runner=ROOT / 'build/ziran-run')
        hashes = {k: digest(v) for k, v in files.items()}
        data = dict(sha256=hashes, cpu=sorted(os.sched_getaffinity(0)), load=os.getloadavg(),
                    hot_code='0', cases={})
        measure(Path(tmp), host, guests, data)
        if hashes != {k: digest(v) for k, v in files.items()}:
            raise RuntimeError('compiler or runner changed during measurement')
        data['load_end'] = os.getloadavg()
        with args.output.open('x') as out:
            json.dump(data, out, indent=2)
            out.write('\n')


if __name__ == '__main__':
    main()
