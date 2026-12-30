"""Measure the Ziran assembler against an independent, mode-specific x86 inventory."""
import argparse
import datetime
from hashlib import sha256
from importlib.metadata import version
from io import BytesIO
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory
from urllib.request import urlopen

import iced_x86 as x86
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'website/scripts'))
import site_assembly
import site_reports as site

VECTORS = {
    16: '5e6a05de45f1b2025cdcc09d94c258b4f216011d8c784035263e1d5204e00551',
    32: 'e009319a36c6a1c305123e51e33f1c911f2796f7434270dec9aefae966f8647a',
    64: '9cb6d6735366af9ca8c8ba4743ec511841db4e31a1252644e3293416a7042179',
}
ENCODINGS = {n: name for name, n in vars(x86.EncodingKind).items() if type(n) is int}


OPTIONS = {name.replace('_', '').upper(): value for name, value in vars(x86.DecoderOptions).items()
           if type(value) is int}


def decoder_options(params):
    match = re.search(r'\bdecopt=(\S+)', params)
    flags = 0
    if match:
        for name in match[1].split(';'):
            flags |= OPTIONS[name.upper().replace('_', '')]
    return flags


def vectors(bits):
    """Prefer simple input without redundant prefixes. Keep the whole inventory."""
    url = f'https://raw.githubusercontent.com/icedland/iced/v1.21.0/src/UnitTests/Intel/Decoder/DecoderTest{bits}.txt'
    digest = sha256()
    selected = {}
    ranks = {}
    with urlopen(url, timeout=30) as stream:
        for line in stream:
            digest.update(line)
            fields = line.decode().strip().split(',')
            if len(fields) < 2 or fields[0].startswith('#') or fields[1].strip() == 'INVALID':
                continue
            data = bytes.fromhex(fields[0])
            flags = decoder_options(fields[-1])
            if flags & x86.DecoderOptions.NO_INVALID_CHECK:
                continue
            ins = x86.Decoder(bits, data, flags).decode()
            if ins.is_invalid or ins.len != len(data) or ins.code != getattr(x86.Code, fields[1].strip().upper(), None):
                continue
            # Prefer the standard decoder. Optional instruction sets such as
            # KNC and MPX reinterpret byte sequences used by other extensions.
            # Using only registers can make opposite ModRM directions spell
            # the same source instruction. Prefer a memory operand that forces
            # the direction, then the shortest available example.
            memory = any(ins.op_kind(i) == x86.OpKind.MEMORY for i in range(ins.op_count))
            rank = (bool(flags), not memory, len(data))
            if ins.code not in ranks or rank < ranks[ins.code]:
                selected[ins.code] = data, flags
                ranks[ins.code] = rank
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


def encoder_sample(bits, name, op):
    # WAIT-prefixed x87 mnemonics decode as two instructions. POP CS and
    # certain MONTMUL address widths have an encoding but no decoder vector.
    if not (op.fwait or name in ('POPW_CS', 'MONTMUL_16', 'MONTMUL_64')):
        raise ValueError(f'No independent sample for {bits}-bit {name}')
    if not op.op_count:
        ins = x86.Instruction.create(op.code)
    elif name.endswith(('_AX', '_CS')):
        ins = x86.Instruction.create_reg(op.code, getattr(x86.Register, name[-2:]))
    else:
        base = {16: x86.Register.BX, 32: x86.Register.EAX, 64: x86.Register.RAX}[bits]
        ins = x86.Instruction.create_mem(op.code, x86.MemoryOperand(base=base))
    encoder = x86.Encoder(bits)
    encoder.encode(ins, 0)
    return ins, encoder.take_buffer(), None


def sample(bits, name, op, samples):
    if op.code not in samples:
        return encoder_sample(bits, name, op)
    data, flags = samples[op.code]
    return x86.Decoder(bits, data, flags).decode(), data, flags


def probe(bits, name, reference, syntax):
    ins, data, flags = reference
    fmt = x86.Formatter(x86.FormatterSyntax.GAS if syntax == 'AT&T' else x86.FormatterSyntax.INTEL)
    fmt.gas_show_mnemonic_size_suffix = True
    fmt.hex_prefix, fmt.hex_suffix = '0x', ''
    fmt.show_branch_size = False
    # MVEX has both a dedicated equality opcode and a general compare
    # with immediate 0. Preserve the explicit predicate for the latter.
    if ins.encoding == x86.EncodingKind.MVEX:
        fmt.use_pseudo_ops = False
    line = fmt.format(ins)
    # Some instructions lose the opcode or operand size when formatted.
    # Preserve it in source using the assembler's explicit spellings.
    mnemonic, space, args = line.partition(' ')
    if syntax == 'Intel' and ins.encoding == x86.EncodingKind.EVEX and (
            ins.rounding_control or ins.suppress_all_exceptions):
        # iced attaches the control to the destination. GNU Intel syntax
        # places it after the registers and before any immediate.
        control = re.search(r'\{(?:r(?:ne|d|u|z)-)?sae\}', args)
        if not control:
            raise ValueError(f'Missing EVEX control in {line}')
        parts = (args[:control.start()] + args[control.end():]).split(',')
        immediate = ins.op_kind(ins.op_count - 1) == x86.OpKind.IMMEDIATE8
        parts.insert(len(parts) - int(immediate), control.group().replace('rne-', 'rn-'))
        args = ','.join(parts)
    if re.fullmatch(r'(FCOMP?|FXCH|FSTP)_ST(I|0_STI)_(DCD0|DCD8|DED0|DDC8|DFC8|DFD0|DFD8)', name):
        mnemonic += '.' + name.rsplit('_', 1)[1].lower()
    elif name == 'FSTPNCE_STI' and mnemonic == 'fstp':
        mnemonic = 'fstp.d9d8'
    elif syntax == 'Intel' and name.startswith(('FSTENV_M', 'FNSTENV_M', 'FLDENV_M',
                                                  'FSAVE_M', 'FNSAVE_M', 'FRSTOR_M')):
        mnemonic += 's' if name.endswith(('14BYTE', '94BYTE')) else 'l'
    elif name == 'PMULHRW_MM_MMM64':
        mnemonic = 'pmulhrwc'  # Cyrix and 3DNow! share the unsuffixed spelling.
    elif name.startswith('CYRIX_D'):
        mnemonic = name.lower()
    elif name.startswith('VIA_UNDOC_'):
        args = args.replace('undoc', 'via_' + name.split('_')[2].lower())
    elif name.startswith('MONTMUL_') and flags is None and int(name.split('_')[1]) != bits:
        mnemonic = 'addr' + name.split('_')[1] + ' ' + mnemonic
    elif name.startswith('VEX_KNC_VPREFETCH'):
        mnemonic += '.knc'
    elif name.startswith('VEX_KNC_UNDOC_'):
        fields = name.lower().split('_')
        mnemonic = 'undoc.' + fields[-4] + '.' + fields[-1]
    elif name.startswith('VEX_KNC_') and name.split('_')[2] in (
            'CLEVICT0', 'CLEVICT1', 'POPCNT', 'TZCNT', 'LZCNT'):
        mnemonic = name.split('_')[2].lower() + '.knc'
    elif name.startswith(('SLDT_', 'STR_', 'LLDT_', 'LTR_', 'VERR_', 'VERW_',
                          'SMSW_', 'LMSW_', 'LKGS_', 'ARPL_')) and 'M16' in name:
        mnemonic = name.split('_')[0].lower() + '.o' + (
            '64' if 'R64M16' in name else '32' if 'R32M16' in name else '16')
    elif name.startswith(('SGDT_M1632', 'SIDT_M1632', 'LGDT_M1632', 'LIDT_M1632')):
        mnemonic = name.split('_')[0].lower() + ('.o16' if name.endswith('_16') else '.o32')
    elif name in ('TPAUSE_R64', 'UMWAIT_R64'):
        mnemonic = name.split('_')[0].lower() + '.w1'
    elif name in ('VMGEXIT_F2', 'SMINT_0F7E'):
        mnemonic = name.lower().replace('_', '.')
    elif name == 'GETSECQ':
        mnemonic, space, args = 'getsecq', '', ''
    elif name.endswith('_RM8_IMM8_82'):
        mnemonic = name.split('_')[0].lower() + '.82' + ('b' if syntax == 'AT&T' else '')
    elif name == 'POPW_CS' and syntax == 'Intel' and bits == 32:
        mnemonic = 'data16 pop'
    elif name in ('PUSHAW', 'POPAW', 'PUSHAD', 'POPAD'):
        mnemonic = name.lower()
    elif name.startswith('JMPE_DISP') and syntax == 'Intel' and int(name[-2:]) != bits:
        mnemonic = 'data' + name[-2:] + ' jmpe'
    elif name.startswith('RESERVEDNOP_'):
        mnemonic = 'reservednop_' + name.rsplit('_', 1)[1].lower()
        if ins.has_rep_prefix:
            mnemonic += '.f3'
    elif re.fullmatch(r'[LMS]FENCE_[EF][0-9A-F]', name):
        mnemonic = name.lower()
    elif name.startswith('PREFETCHRESERVED'):
        mnemonic = name.split('_')[0].lower()
    elif name.startswith('NOP_RM') and syntax == 'Intel' and args.startswith('['):
        args = {'16': 'word', '32': 'dword', '64': 'qword'}[name[6:]] + ' ptr ' + args
    elif name in ('IRETW', 'PUSHFW', 'POPFW'):
        mnemonic = name.lower()
    elif name.startswith('SAL_RM'):
        mnemonic = 'sal.alt' + (mnemonic[3:] if syntax == 'AT&T' else '')
    elif name.endswith(('_F6R1', '_F7R1')) and name.startswith('TEST_'):
        mnemonic = mnemonic.replace('test', 'test.alt', 1)
    elif name.startswith('MOV_') and 'SREG' in name and x86.OpKind.MEMORY in (
            ins.op0_kind, ins.op1_kind):
        mnemonic = 'mov.o' + ('64' if 'R64M16' in name else '32' if 'R32M16' in name else '16')
    elif mnemonic in ('vmovss', 'vmovsd', 'vmovsh') and name.endswith(('_0F11', '_MAP5_11')):
        mnemonic += '.store'
    elif re.match(r'^(?:(?:VEX|EVEX)_V)?MOVQ_', name) and '_RM64' in name:
        mnemonic += '.rm64'
    elif '_R64' in name and mnemonic.removeprefix('v') in (
            'movmskps', 'movmskpd', 'pmovmskb', 'pextrb', 'pextrw', 'pinsrb', 'pinsrw',
            'extractps', 'movw'):
        mnemonic += '.w1'
    line = mnemonic + space + args
    # The same source can denote VEX or EVEX with low registers. Ask for
    # the exact form under test even when the shorter encoding is valid.
    if ins.encoding == x86.EncodingKind.EVEX:
        line = '{evex} ' + line
    elif ins.encoding == x86.EncodingKind.MVEX:
        # iced prints every unnamed KNC opcode as 'undoc'. Qualify the
        # mnemonic with its public Code identifier to retain the distinction.
        if name.startswith('MVEX_UNDOC_'):
            _, operands = line.split(' ', 1)
            line = 'vundoc_' + name.split('_512_')[1].lower() + ' ' + operands
        line = '{mvex} ' + line
    mode = f'.code{bits}\n' if bits != 64 else ''
    dialect = '.intel_syntax noprefix\n' if syntax == 'Intel' else ''
    source = f'.text\n{mode}{dialect}{line}\n'
    actual, error = assemble(source)
    ok = actual == data
    if actual and flags is not None:
        decoded = x86.Decoder(bits, actual, flags).decode()
        ok = decoded.len == len(actual) and decoded == ins
    method = 'encoder' if flags is None else 'decoder' + (f' flags {flags:#x}' if flags else '')
    detail = f'{line} · {method} {data.hex()} · ' + (error or f'output {actual.hex() if actual else "empty"}')
    return dict(id=f'{name}/{syntax}', status='pass' if ok else 'fail', detail=detail)


def check_selectors():
    """Register results alone cannot distinguish the two ModRM directions."""
    from scalar import carry_vectors, direction_vectors, ins

    targets = [v.target for v in direction_vectors()]
    targets.extend(v.target for v in carry_vectors() if v.target[0].startswith('{load} '))
    # Put each extension bit on a different side of ModRM, including REX-only
    # byte register spellings. The portable probes use low registers.
    for suffix, high, low in [('b', 'r9b', 'dil'), ('w', 'r10w', 'cx'),
                              ('l', 'r11d', 'edx'), ('q', 'r12', 'rax')]:
        for dest, src in [(high, low), (low, high)]:
            for op in ('add', 'mov', 'cmp'):
                targets.append(tuple('{load} ' + text for text in ins(op, suffix, dest, src)))
    with TemporaryDirectory(prefix='assembly-selectors-') as tmp:
        obj = Path(tmp) / 'reference.o'
        for pair in targets:
            for prefix, line in zip(('', '.intel_syntax noprefix\n'), pair):
                source = f'.text\n{prefix}{line}\n'
                subprocess.run(['as', '--64', '-o', obj, '-'], input=source.encode(), check=True, timeout=5)
                expected = ELFFile(BytesIO(obj.read_bytes())).get_section_by_name('.text').data()
                actual, error = assemble(source)
                if actual != expected:
                    got = error if actual is None else actual.hex()
                    raise ValueError(f'{line}: expected GNU bytes {expected.hex()}, got {got}')
    print(f'x86-64: verified {2 * len(targets)} GNU selector encodings')


def check_decorators():
    """Exercise every 64-bit EVEX rounding and SAE form independently of the inventory."""
    registers = {'XMM': x86.Register.XMM1, 'YMM': x86.Register.YMM1, 'ZMM': x86.Register.ZMM1,
                 'R32': x86.Register.EAX, 'R64': x86.Register.RAX, 'K': x86.Register.K1}
    kinds = {v: k for k, v in vars(x86.OpCodeOperandKind).items() if type(v) is int}
    # Every signed/unsigned 32-bit integer is exactly representable in a
    # double. iced flags these encodings as ER but omits the control when
    # formatting, and GNU as rejects it. Test the rejection separately.
    exact = {
        'EVEX_VCVTSI2SD_XMM_XMM_RM32_ER': ('vcvtsi2sdl %edx,{},%xmm2,%xmm1', 'vcvtsi2sd xmm1,xmm2,edx,{}'),
        'EVEX_VCVTUSI2SD_XMM_XMM_RM32_ER': ('vcvtusi2sdl %edx,{},%xmm2,%xmm1', 'vcvtusi2sd xmm1,xmm2,edx,{}'),
        'EVEX_VCVTDQ2PD_ZMM_K1Z_YMMM256B32_ER': ('vcvtdq2pd {},%ymm2,%zmm1', 'vcvtdq2pd zmm1,ymm2,{}'),
        'EVEX_VCVTUDQ2PD_ZMM_K1Z_YMMM256B32_ER': ('vcvtudq2pd {},%ymm2,%zmm1', 'vcvtudq2pd zmm1,ymm2,{}'),
    }
    rejected = 0
    counts = [0, 0]
    failures = total = 0
    for name, code in vars(x86.Code).items():
        if not name.startswith('EVEX_'):
            continue
        op = x86.OpCodeInfo(code)
        if not op.mode64 or not (op.can_use_rounding_control or op.can_suppress_all_exceptions):
            continue
        if name in exact:
            for prefix, spelling in zip(('', '.intel_syntax noprefix\n'), exact[name]):
                for mode in ('rn', 'rd', 'ru', 'rz'):
                    line = spelling.format('{' + mode + '-sae}')
                    data, error = assemble('.text\n' + prefix + '{evex} ' + line + '\n')
                    if data is not None or 'relocation' in error:
                        raise ValueError(f'Unexpected rounding on exact conversion: {line}')
                    rejected += 1
            continue
        counts[0] += int(op.can_use_rounding_control)
        counts[1] += int(op.can_suppress_all_exceptions)
        controls = [x86.RoundingControl.ROUND_TO_NEAREST, x86.RoundingControl.ROUND_DOWN,
                    x86.RoundingControl.ROUND_UP, x86.RoundingControl.ROUND_TOWARD_ZERO]
        if not op.can_use_rounding_control:
            controls = []
        if op.can_suppress_all_exceptions:
            controls.append(x86.RoundingControl.NONE)
        for high in (False, True):
            ins = x86.Instruction()
            ins.code = code
            for i, kind in enumerate(op.op_kinds()):
                if kind == x86.OpCodeOperandKind.IMM8:
                    ins.set_op_kind(i, x86.OpKind.IMMEDIATE8)
                    ins.immediate8 = 0x93  # Avoid comparison aliases.
                else:
                    family = kinds[kind].split('_')[0]
                    # Exercise R, R', X, B and V' across the register files.
                    offset = 0 if not high else 5 if family == 'K' else 12 if family.startswith('R') else 27
                    ins.set_op_register(i, registers[family] + i + offset)
            if high and op.can_use_op_mask_register:
                ins.op_mask = x86.Register.K7
                ins.zeroing_masking = op.can_use_zeroing_masking
            for control in controls:
                ins.rounding_control = control
                ins.suppress_all_exceptions = control == x86.RoundingControl.NONE
                encoder = x86.Encoder(64)
                encoder.encode(ins, 0)
                data = encoder.take_buffer()
                decoded = x86.Decoder(64, data).decode()
                if decoded != ins or decoded.len != len(data):
                    raise ValueError(f'Invalid EVEX reference for {name}: {data.hex()}')
                for syntax in ('AT&T', 'Intel'):
                    result = probe(64, name, (decoded, data, None), syntax)
                    total += 1
                    if result['status'] != 'pass':
                        print(result['id'], result['detail'])
                        failures += 1
    print(f'EVEX 64-bit: {counts[0]} rounding forms, {counts[1]} SAE forms, '
          f'{total - failures}/{total} exact encodings passed, {rejected} invalid controls rejected')
    if counts != [188, 100] or total != 3408 or rejected != 32 or failures:
        raise SystemExit('Incomplete EVEX decorator coverage')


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
        if measure:
            reference = sample(bits, name, op, samples)
            cases = [probe(bits, name, reference, syntax) for syntax in ('AT&T', 'Intel')]
            results.extend(cases)
        status = 'untested' if not cases else 'pass' if all(c['status'] == 'pass' for c in cases) else 'fail'
        features.append(dict(id=name, name=op.instruction_string, category=ENCODINGS[op.encoding],
                             url=site_assembly.REFERENCE, status=status, cases=[c['id'] for c in cases]))
    return dict(features=features, results=results, categories=sorted({f['category'] for f in features}),
                summary={'features': len(features)}, bits=bits, vectors=VECTORS[bits],
                utc=datetime.datetime.now(datetime.UTC).date().isoformat())


def check_saved(key, bits, *, replay=False):
    """Audit recorded results and optionally reassemble each source against its reference."""
    suite = site.read_snapshot(key)[key]
    site_assembly.validate(suite)
    if suite['bits'] != bits or suite['vectors'] != VECTORS[bits]:
        raise ValueError(f'Unexpected mode or decoder vectors for {key}')
    results = {row['id']: row for row in suite['results']}
    rows = {row['id']: row for row in suite['features']}
    expected = inventory(bits, False)['features']
    if len(expected) != site_assembly.TOTALS[bits] or rows.keys() != {row['id'] for row in expected}:
        raise ValueError(f'Incorrect instruction inventory for {key}')
    for item in expected:
        name = item['id']
        row = rows[name]
        if any(row[field] != item[field] for field in ('category', 'name', 'url')):
            raise ValueError(f'Incorrect instruction metadata for {key}/{name}')
        cases = [name + '/' + syntax for syntax in ('AT&T', 'Intel')]
        if row['cases'] != cases or row['status'] != 'pass':
            raise ValueError(f'Missing successful AT&T and Intel cases for {key}/{name}')
        code = getattr(x86.Code, name)
        reference = None
        for case in cases:
            source, method, output = results[case]['detail'].split(' · ')
            if not source or not output.startswith('output '):
                raise ValueError(f'Missing assembler output for {key}/{case}')
            if reference is not None and reference != method:
                raise ValueError(f'Dialects use different samples for {key}/{case}')
            reference = method
            mode, data = method.rsplit(' ', 1)
            data = bytes.fromhex(data)
            actual = bytes.fromhex(output.removeprefix('output '))
            if replay:
                directive = f'.code{bits}\n' if bits != 64 else ''
                dialect = '.intel_syntax noprefix\n' if case.endswith('/Intel') else ''
                current, error = assemble(f'.text\n{directive}{dialect}{source}\n')
                if not current:
                    raise ValueError(f'Failed to assemble {key}/{case}: {error}')
            if mode == 'encoder':
                _, generated, _ = encoder_sample(bits, name, x86.OpCodeInfo(code))
                valid = data == generated == actual and (not replay or current == generated)
            else:
                match = re.fullmatch(r'decoder(?: flags (0x[0-9a-f]+))?', mode)
                if not match:
                    raise ValueError(f'Invalid decoder settings for {key}/{case}')
                flags = int(match[1] or '0', 16)
                operand = x86.Decoder(bits, data, flags).decode()
                result = x86.Decoder(bits, actual, flags).decode()
                valid = (not flags & x86.DecoderOptions.NO_INVALID_CHECK and
                         operand.code == code and operand.len == len(data) and
                         result.len == len(actual) and result == operand)
                if replay:
                    rebuilt = x86.Decoder(bits, current, flags).decode()
                    valid = valid and rebuilt.len == len(current) and rebuilt == operand
            if not valid:
                raise ValueError(f'Incorrect encoding for {key}/{case}')
    action = 'saved and rebuilt' if replay else 'saved'
    print(f'{key}: verified {len(rows)} forms and {len(results)} {action} encodings')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--inventory-only', action='store_true')
    mode.add_argument('--check-decorators', action='store_true', help='Check 64-bit EVEX rounding and SAE bytes offline')
    mode.add_argument('--check-current', action='store_true', help='Reassemble and verify every saved source offline')
    mode.add_argument('--check-saved', action='store_true', help='Verify the complete saved inventory offline')
    parser.add_argument('--require-complete', action='store_true')
    args = parser.parse_args()
    if version('iced-x86') != '1.21.0':
        raise ValueError('Expected iced-x86 1.21.0')
    if args.check_saved:
        for key, bits in site_assembly.MODES.items():
            check_saved(key, bits)
        return
    if not args.inventory_only:
        subprocess.run(['make', '-s', 'build/ziran-asm'], cwd=ROOT, check=True)
        if assemble('.text\nnop\n')[0] != b'\x90':
            raise ValueError('Assembler smoke test failed')
    binary = ROOT / 'build/ziran-asm'
    digest = sha256(binary.read_bytes()).hexdigest() if not args.inventory_only else None
    if args.check_current or args.check_decorators:
        if args.check_current:
            check_selectors()
            for key, bits in site_assembly.MODES.items():
                check_saved(key, bits, replay=True)
        else:
            check_decorators()
        if sha256(binary.read_bytes()).hexdigest() != digest:
            raise ValueError('Assembler changed during measurement')
        return
    reports = {key: inventory(bits, not args.inventory_only)
               for key, bits in site_assembly.MODES.items()}
    if digest and sha256(binary.read_bytes()).hexdigest() != digest:
        raise ValueError('Assembler changed during measurement')
    catalog = site.saved_cards()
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
