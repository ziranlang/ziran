"""Time the current checkout against FTLC and an optional reference compiler."""
import argparse
import json
import os
from pathlib import Path
import statistics
import tempfile

from compare import HOST, READER, ROOT, call_chain, command, digest, inputs, timed


def additional_inputs(work):
    yield 'hello', ROOT / 'tests/benchmarks/zx01/comparison/hello.c', b'Hello, world!\n'
    yield 'metadata', ROOT / 'spec/zx-spec/tests/metadata.c', (
        b'ZX01 canonical metadata: integer boundaries, block prefixes and exact UTF-16 passed\n')
    # All functions are called. Keep the call depth constant as the file grows.
    for count in (512, 2048):
        yield f'calls-{count}', *call_chain(work / f'calls-{count}.c', count)


def macro_inputs(work):
    # A long final argument used to trigger reallocation of every prior one.
    # The last operand also exercises nested expansion and repeated use.
    for count in (128, 512, 2048):
        source = work / f'macros-{count}.c'
        rows = ''.join(f'ROW({i},1,2,3,4,5,6,7,8,SUM(9,10+11+12+13+14+15+16+17)),\n'
                       for i in range(count))
        source.write_text('#define SUM(x,y) ((x)+(y))\n'
                          '#define ROW(a,b,c,d,e,f,g,h,i,j) ((a)+(b)+(i)+(j)+(j))\n'
                          'static int values[]={\n' + rows + '};\n'
                          'int main(void){for(int i=0;i<' + str(count) + ';i++)'
                          'if(values[i]!=i+243)return 1;return 0;}\n')
        yield f'macros-{count}', source, b''


def switch_inputs(work):
    # An odd stride permutes each power-of-two range. Exercise every label and
    # the default, with a distinct return value for every successful lookup.
    for count in (32, 128, 512):
        source = work / f'switch-{count}.c'
        order = [(i * 73) % count for i in range(count)]
        cases = ''.join(f'case {3*i}: return {i ^ 57};\n' for i in order)
        source.write_text('static int pick(int n){switch(n){\n' + cases +
                          'default:return -1;}}\nint main(void){for(int i=0;i<' + str(count) +
                          ';i++)if(pick(i*3)!=(i^57)||pick(i*3+1)!=-1)return 1;return 0;}\n')
        yield f'switch-{count}', source, b''


def literal_inputs(work):
    # Equal-length strings with an embedded NUL exercise byte-based interning.
    # Each executable checks every row, including the bytes following the NUL.
    for count in (256, 1024, 4096):
        source = work / f'literals-{count}.c'
        rows = ''.join(f'"entry.{i:05d}\\0tail",\n' for i in range(count))
        source.write_text('static const char *const words[]={\n' + rows + '};\n'
                          'int main(void){for(unsigned i=0;i<' + str(count) + ';i++){'
                          'unsigned x=0;for(int j=6;j<11;j++)x=x*10+words[i][j]-48;'
                          'if(x!=i||words[i][11]||words[i][12]!=116)return 1;}return 0;}\n')
        yield f'literals-{count}', source, b''


def static_inputs(work):
    # Read both elements of each distinct object, including block-scope statics.
    for count in (128, 512, 2048):
        source = work / f'statics-{count}.c'
        rows = [f'static int a{i}[2]={{{i},{i+1}}};\n' for i in range(count)]
        source.write_text(''.join(rows[:count//2]) + 'int main(void){\n' +
                          ''.join(rows[count//2:]) + 'int s=0;for(int j=0;j<2;j++){\n' +
                          ''.join(f's+=a{i}[j];\n' for i in range(count)) +
                          f'}}return s!={count*count};}}\n')
        yield f'statics-{count}', source, b''


def signed_inputs(work):
    # Mimic dense offset tables ending in negative sentinel values.
    for count in (256, 4096, 32768):
        source = work / f'signed-{count}.c'
        start = count * 7 // 8
        rows = ','.join(str(start - i) for i in range(count))
        source.write_text('static const int offsets[]={' + rows + '};\n'
                          'int main(void){for(int i=0;i<' + str(count) + ';i++)'
                          'if(offsets[i]!=' + str(start) + '-i)return 1;return 0;}\n')
        yield f'signed-{count}', source, b''


def round_order(tools, index):
    # Rotate through compiler positions, then balance the two portable builds.
    # Rotating alone puts adjacent tools in the same order in all but one round.
    order = list(tools)
    start = index % len(order)
    order = order[start:] + order[:start]
    if 'reference-guest' in order:
        a, b = order.index('guest'), order.index('reference-guest')
        if (a > b) != bool(index % 2):
            order[a], order[b] = order[b], order[a]
    return order


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--case', help='measure one named workload from the selected suite')
    parser.add_argument('--all-hosts', action='store_true', help='include TCC, Clang and GCC')
    parser.add_argument('--host', type=Path, default=HOST)
    suite = parser.add_mutually_exclusive_group()
    suite.add_argument('--additional', action='store_const', dest='cases', const=additional_inputs)
    suite.add_argument('--macros', action='store_const', dest='cases', const=macro_inputs)
    suite.add_argument('--switches', action='store_const', dest='cases', const=switch_inputs)
    suite.add_argument('--literals', action='store_const', dest='cases', const=literal_inputs)
    suite.add_argument('--statics', action='store_const', dest='cases', const=static_inputs)
    suite.add_argument('--signed', action='store_const', dest='cases', const=signed_inputs)
    parser.set_defaults(cases=inputs)
    parser.add_argument('--reference', type=Path)
    parser.add_argument('--guest', type=Path)
    parser.add_argument('--reference-guest', type=Path, help='second portable image on the same host')
    parser.add_argument('--rounds', type=int, default=30)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    # Hold the executable inode across atomic checkout rebuilds. Linux resolves
    # this path in the benchmark process even after the name is replaced.
    with args.host.open('rb') as executable:
        measure(args, Path(f'/proc/{os.getpid()}/fd/{executable.fileno()}'), parser)


def measure(args, host, parser):
    tools = {'Ziran': host, 'FTLC': 'ftlc'}
    if args.all_hosts:
        tools.update(TCC='tcc', Clang='clang', GCC='gcc')
    if args.reference:
        tools['reference'] = args.reference.resolve()
    if args.guest:
        tools['guest'] = host
    if args.reference_guest:
        if not args.guest:
            parser.error('--reference-guest requires --guest')
        tools['reference-guest'] = host
    files = {'host': host}
    if args.reference:
        files['reference'] = args.reference.resolve()
    if args.guest:
        files['guest'] = args.guest.resolve()
        files['runner'] = ROOT / 'build/ziran-run'
    if args.reference_guest:
        files['reference-guest'] = args.reference_guest.resolve()
    hashes = {key: digest(path) for key, path in files.items()}
    data = dict(sha256=hashes, cpu=sorted(os.sched_getaffinity(0)), load=os.getloadavg(),
                hot_code=os.environ.get('ZIRAN_HOT_CODE'), pinned_host=True, cases={})
    if args.reference_guest:
        data['guest_order'] = 'alternating, guest first in round 1'
    runner = files.get('runner')
    runner_stat = runner.stat() if runner else None
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=folder, ZIRAN_COMPILER_PROFILE='0')
        for label, source, expected in args.cases(work):
            if args.case and args.case != label:
                continue
            rows = {key: [] for key in tools}
            reference = None
            earlier = None
            for i in range(args.rounds):
                for key in round_order(tools, i):
                    portable = key in ('guest', 'reference-guest')
                    zx = portable or key in ('Ziran', 'reference')
                    target = 'Ziran ZX' if portable else ('Ziran' if zx else key)
                    dest = work / ('app.zx' if zx else 'app')
                    dest.unlink(missing_ok=True)
                    cmd = command(target, source, dest, files[key] if portable else None)
                    cmd[0] = tools[key]
                    row, _ = timed(cmd, env)
                    if zx:
                        timed([READER, dest], env)
                        image = digest(dest)
                        # Earlier code generators may use a different layout. Only
                        # allow this when the executable has a checked result.
                        if key == 'reference-guest' and expected is not None:
                            if earlier is None:
                                earlier = image
                            if earlier != image:
                                raise RuntimeError(f'{label} reference guest output changed')
                        else:
                            if reference is None:
                                reference = image
                            if image != reference:
                                raise RuntimeError(f'{label} image changed with {key}')
                    if expected is not None:
                        _, output = timed([host, 'run', dest] if zx else [dest], env)
                        if output != expected:
                            raise RuntimeError(f'{label} failed with {key}')
                    rows[key].append(row)
                if runner and runner.stat() != runner_stat:
                    runner_stat = runner.stat()
                    if digest(runner) != hashes['runner']:
                        raise RuntimeError(f'runner changed during {label} round {i + 1}')
            data['cases'][label] = dict(source=digest(source), image=reference, results=rows)
            if earlier is not None:
                data['cases'][label]['reference_guest_image'] = earlier
            print(label, {k: statistics.median(r['ms'] for r in v) for k, v in rows.items()}, flush=True)
    if not data['cases']:
        parser.error(f'unknown workload in selected suite: {args.case}')
    changed = [key for key, path in files.items() if hashes[key] != digest(path)]
    if changed:
        raise RuntimeError('compiler changed during run: ' + ', '.join(changed))
    data['host_at_end'] = digest(args.host)
    data['load_end'] = os.getloadavg()
    with args.output.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main()
