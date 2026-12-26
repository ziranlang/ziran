"""Exercise executable and exact shared-library PC attribution in private files."""
import importlib.util
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from unittest.mock import patch

HERE = Path(__file__).resolve().parent


def main():
    spec = importlib.util.spec_from_file_location('sampler', HERE / 'sample-hotspots.py')
    sampler = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sampler)
    with tempfile.TemporaryDirectory(prefix='sample-objects-', dir=os.getenv('TMPDIR')) as temporary:
        work = Path(temporary)
        library = work / 'libfixture.so'
        helper = work / 'sample.so'
        binary = work / 'ziran-compile'
        function = '''#include <stdint.h>
__attribute__((noinline)) uint64_t NAME(uint64_t n) {
  uint64_t x = 1;
  for (uint64_t i = 0; i < n; i++) x = x * 1664525 + 1013904223;
  return x;
}
'''
        aliases = '''
int fixture_alias_target(int x) { return x + 2; }
extern __typeof(fixture_alias_target) fixture_alias __attribute__((alias("fixture_alias_target")));
'''
        subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        '-x', 'c', '-', '-o', library],
                       input=function.replace('NAME', 'fixture_library') + aliases,
                       text=True, check=True, timeout=30)
        source = function.replace('NAME', 'fixture_main') + '''
extern uint64_t fixture_library(uint64_t);
int main(void) {
  volatile uint64_t x = fixture_main(500000000);
  x ^= fixture_library(500000000);
  return x != 0;
}
'''
        subprocess.run(['cc', '-O2', '-fPIE', '-pie', '-Wall', '-Wextra', '-Werror', '-x', 'c', '-',
                        '-L', work, '-Wl,-rpath,' + str(work), '-lfixture', '-o', binary],
                       input=source, text=True, check=True, timeout=30)
        subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        HERE / 'sample-hotspots.c', '-ldl', '-o', helper], check=True, timeout=30)
        env = dict(os.environ, LD_PRELOAD=str(helper), ZIRAN_SAMPLE_PREFIX=str(work / 'pc'))
        subprocess.run([binary, 'build'], env=env, check=True, timeout=15)
        stream, = work.glob('pc-*.bin')
        raw = stream.read_bytes()
        magic, base, extent = struct.unpack_from('=QQQ', raw)
        assert magic == 0x5a4952414e504331 and base and extent and len(raw) % 8 == 0
        pcs = struct.unpack_from(f'={len(raw) // 8 - 3}Q', raw, 24)
        sampler.COMPILER = binary
        result = sampler.object_samples(stream.with_suffix('.images'), pcs)
        main_object, = [o for o in result['objects'] if o['path'] == '$COMPILER']
        library_object, = [o for o in result['objects'] if o['path'] == str(library)]
        assert main_object['functions'].get('fixture_main', 0) >= 2
        assert library_object['functions'].get('fixture_library', 0) >= 2
        assert library_object['sha256'] == sampler.digest(library)
        assert all(a['attribution'] == 'dynamic symbol range'
                   for a in library_object['addresses'].values()
                   if a.get('function') == 'fixture_library')
        # Preserve samples whose object cannot be determined; never discard them.
        unknown = sampler.object_samples(stream.with_suffix('.images'), [1])
        assert unknown['unmapped_or_ambiguous'] == {'0x1': 1}
        unresolved = sampler.dynamic_symbols(library, [0])
        assert unresolved[0]['function'] == '??' and unresolved[0]['attribution'] == 'unresolved'
        symbols = subprocess.check_output(['nm', '-D', '-S', '--defined-only', library], text=True)
        symbols = {fields[3]: (int(fields[0], 16), int(fields[1], 16))
                   for line in symbols.splitlines() if len(fields := line.split()) == 4}
        start, size = symbols['fixture_library']
        bounds = sampler.dynamic_symbols(library, [start - 1, start, start + size - 1, start + size])
        assert bounds[start]['function'] == bounds[start + size - 1]['function'] == 'fixture_library'
        assert bounds[start - 1]['function'] != 'fixture_library'
        assert bounds[start + size]['function'] != 'fixture_library'
        alias, _ = symbols['fixture_alias']
        ambiguous = sampler.dynamic_symbols(library, [alias])[alias]
        assert ambiguous['function'] == '??'
        assert {s['name'] for s in ambiguous['symbol_candidates']} == {'fixture_alias', 'fixture_alias_target'}
        with patch.object(sampler, 'symbolize', return_value={0: dict(function='unproven', location='fixture.c:0')}):
            assert sampler.dynamic_symbols(library, [0])[0]['function'] == '??'
        with patch.object(sampler, 'symbolize', return_value={alias: dict(function='one_alias', location='fixture.c:12')}):
            assert len(sampler.dynamic_symbols(library, [alias])[alias]['symbol_candidates']) == 2
        inventory = stream.with_suffix('.images').read_text()
        duplicate = work / 'ambiguous.images'
        duplicate.write_text(inventory + f'{base:x} {base:x} {base + extent:x}\tother-object\n')
        pc = next(pc for pc in pcs if base <= pc < base + extent)
        assert sampler.object_samples(duplicate, [pc])['unmapped_or_ambiguous'] == {hex(pc): 1}
        # ET_EXEC addresses are already ELF virtual addresses: base is zero.
        subprocess.run(['cc', '-O2', '-fno-pie', '-no-pie', '-Wall', '-Wextra', '-Werror',
                        '-x', 'c', '-', '-L', work, '-Wl,-rpath,' + str(work), '-lfixture', '-o', binary],
                       input=source, text=True, check=True, timeout=30)
        env['ZIRAN_SAMPLE_PREFIX'] = str(work / 'fixed')
        subprocess.run([binary, 'build'], env=env, check=True, timeout=15)
        fixed, = work.glob('fixed-*.bin')
        fixed_raw = fixed.read_bytes()
        assert struct.unpack_from('=QQQ', fixed_raw)[1] == 0
        fixed_pcs = struct.unpack_from(f'={len(fixed_raw) // 8 - 3}Q', fixed_raw, 24)
        fixed_result = sampler.object_samples(fixed.with_suffix('.images'), fixed_pcs)
        fixed_main, = [o for o in fixed_result['objects'] if o['path'] == '$COMPILER']
        assert fixed_main['base'] == 0 and fixed_main['functions'].get('fixture_main', 0) >= 2
        print('samples', len(pcs), 'main', main_object['sample_count'],
              'library', library_object['sample_count'],
              'PIE/non-PIE, bounds, aliases, missing lines and conservation passed')


if __name__ == '__main__':
    main()
