"""Measure the Ziran assembler against an independent, mode-specific x86 inventory."""
import argparse
import datetime
from hashlib import sha256
from importlib.metadata import version
from io import BytesIO
from pathlib import Path
import subprocess
import sys
from urllib.request import urlopen

import iced_x86 as x86
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'scripts'))
import site_assembly
import site_coverage as site

VECTORS = {
    16: '5e6a05de45f1b2025cdcc09d94c258b4f216011d8c784035263e1d5204e00551',
    32: 'e009319a36c6a1c305123e51e33f1c911f2796f7434270dec9aefae966f8647a',
    64: '9cb6d6735366af9ca8c8ba4743ec511841db4e31a1252644e3293416a7042179',
}
ENCODINGS = {n: name for name, n in vars(x86.EncodingKind).items() if type(n) is int}


def vectors(bits):
    """Prefer simple input without redundant prefixes. Keep the whole inventory."""
    url = f'https://raw.githubusercontent.com/icedland/iced/v1.21.0/src/UnitTests/Intel/Decoder/DecoderTest{bits}.txt'
    digest = sha256()
    selected = {}
    with urlopen(url, timeout=30) as stream:
        for line in stream:
            digest.update(line)
            fields = line.decode().strip().split(',')
            if len(fields) < 2 or fields[0].startswith('#') or fields[1].strip() == 'INVALID':
                continue
            data = bytes.fromhex(fields[0])
            ins = x86.Decoder(bits, data).decode()
            if ins.is_invalid or ins.len != len(data) or ins.code != getattr(x86.Code, fields[1].strip().upper(), None):
                continue
            if ins.code not in selected or len(data) < len(selected[ins.code]):
                selected[ins.code] = data
    if digest.hexdigest() != VECTORS[bits]:
        raise ValueError(f'Changed upstream vectors for {bits}-bit mode')
    return selected


def assemble(source):
    run = subprocess.run([ROOT / 'build/ziran-asm', '-', '-o', '-'], input=source.encode(),
                         capture_output=True, timeout=3)
    if run.returncode == 1:
        return None, run.stderr.decode(errors='replace').strip()[:200]
    run.check_returncode()
    obj = ELFFile(BytesIO(run.stdout))
    if obj['e_machine'] != 'EM_X86_64' or obj['e_type'] != 'ET_REL':
        raise ValueError('Expected x86-64 relocatable object')
    text = obj.get_section_by_name('.text')
    if any(s['sh_type'] in ('SHT_REL', 'SHT_RELA') and s['sh_size'] and
           s['sh_info'] == obj.get_section_index('.text') for s in obj.iter_sections()):
        return None, 'unresolved .text relocation'
    return text.data(), ''


def probe(bits, name, data, syntax):
    ins = x86.Decoder(bits, data).decode()
    fmt = x86.Formatter(x86.FormatterSyntax.GAS if syntax == 'AT&T' else x86.FormatterSyntax.INTEL)
    fmt.gas_show_mnemonic_size_suffix = True
    fmt.hex_prefix, fmt.hex_suffix = '0x', ''
    fmt.show_branch_size = False
    line = fmt.format(ins)
    source = '.text\n' + ('.intel_syntax noprefix\n' if syntax == 'Intel' else '') + line + '\n'
    actual, error = assemble(source)
    ok = False
    if actual:
        decoded = x86.Decoder(bits, actual).decode()
        ok = decoded.len == len(actual) and decoded == ins
    detail = f'{line} · reference {data.hex()} · ' + (error or f'output {actual.hex() if actual else "empty"}')
    return dict(id=f'{name}/{syntax}', status='pass' if ok else 'fail', detail=detail)


def inventory(bits, measure):
    samples = vectors(bits) if measure else {}
    features, results = [], []
    for name, code in vars(x86.Code).items():
        if type(code) is not int:
            continue
        op = x86.OpCodeInfo(code)
        if not op.is_instruction or not getattr(op, f'mode{bits}'):
            continue
        cases = []
        if code in samples:
            cases = [probe(bits, name, samples[code], syntax) for syntax in ('AT&T', 'Intel')]
            results.extend(cases)
        status = 'untested' if not cases else 'pass' if all(c['status'] == 'pass' for c in cases) else 'fail'
        features.append(dict(id=name, name=op.instruction_string, category=ENCODINGS[op.encoding],
                             url=site_assembly.REFERENCE, status=status, cases=[c['id'] for c in cases]))
    return dict(features=features, results=results, categories=sorted({f['category'] for f in features}),
                summary={'features': len(features)}, bits=bits, vectors=VECTORS[bits],
                utc=datetime.datetime.now(datetime.UTC).date().isoformat())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--require-complete', action='store_true')
    args = parser.parse_args()
    if version('iced-x86') != '1.21.0':
        raise ValueError('Expected iced-x86 1.21.0')
    if not args.inventory_only:
        subprocess.run(['make', '-s', 'build/ziran-asm'], cwd=ROOT, check=True)
        if assemble('.text\nnop\n')[0] != b'\x90':
            raise ValueError('Assembler smoke test failed')
    catalog = site.saved_cards()
    reports = {key: inventory(bits, bits == 64 and not args.inventory_only)
               for key, bits in site_assembly.MODES.items()}
    incomplete = False
    for key, suite in reports.items():
        counts = site_assembly.render(site, catalog, key, suite)
        print(key, 'passed, failing, untested', counts)
        incomplete |= any(counts[1:])
    site.format_catalog(catalog, list(reports))
    if args.require_complete and incomplete:
        raise SystemExit('Incomplete x86 instruction coverage')


if __name__ == '__main__':
    main()
