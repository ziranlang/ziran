"""Run Shovey's original Classic replay on the paired LÖVE workload hosts."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import re
from statistics import median
import sys
import tempfile
import zipfile

import phases
import run

HERE = Path(__file__).resolve().parent
BENCH = HERE.parents[1]
sys.path.extend([str(BENCH), str(BENCH / 'love')])
from love import run as workloads
import page_inputs

MODULES = ('json', 'rules', 'levels', 'engine', 'level_replay')
BOARDS = 'levels/approved.boards'
REFERENCE = '9bb4ad0d3fcc6946ea507fd7c52633dd22dff07d0ce05b20754e97364f3ea7de'
PAIRS = 7
FIELDS = ('setup', 'actions', 'encode', 'collect')


def game_sources():
    return [BOARDS, *(f'game/puzzle/{name}.lua' for name in MODULES)]


def lua51(text, name):
    """Lower only the five scoped continue labels used by the game."""
    labels = {'json': {'chunk': 1}, 'rules': {
        'emitter': 1, 'shooter': 2, 'block': 2, 'step_direction': 4}}
    for label, count in labels.get(name, {}).items():
        jump = 'goto next_' + label
        marker = '::next_' + label + '::'
        if text.count(marker) != 1 or text.count(jump) != count:
            raise ValueError(f'Unexpected Shovey loop at {label}')
        prefix, suffix = text.split(marker)
        indent = prefix.split('\n')[-1]
        closing = f'\n{indent}end\n{indent}'
        opening = f'\n{indent}do\n'
        pos = prefix.rfind(opening)
        if pos < 0 or not prefix.endswith(closing) or prefix[pos:].count(jump) != count:
            raise ValueError(f'Unexpected Shovey scope at {label}')
        body = prefix[pos + len(opening):-len(closing)]
        text = (prefix[:pos] + f'\n{indent}repeat\n' + body.replace(jump, 'break')
                + f'\n{indent}until true' + suffix)
    if re.search(r'\bgoto\s+\w+|::\w+::', text):
        raise ValueError('Unknown campaign jump')
    return text.replace('bit.', 'flags.')


def package(web=False):
    """Bind relative imports once, preserving each chunk's private locals."""
    boards = (run.APP / BOARDS).read_bytes()
    if b']==]' in boards or b'\r' in boards or not boards.startswith(b'SHOVEYBOARDS 1\n175\n'):
        raise ValueError('Unexpected campaign format')
    chunks = ['local approved = [==[' + boards.decode('ascii') + ']==]']
    if web:
        chunks.append((HERE / 'campaign_flags.lua').read_text())
    for name in MODULES:
        text = (run.APP / 'game/puzzle' / (name + '.lua')).read_text()
        if name == 'level_replay':
            text = phases.instrument(text)
        if web:
            text = lua51(text, name)
        chunks.append(f'modules["./{name}"] = (function(require, print)\n{text}\nend)(resolve, collect)')
    template = (HERE / 'campaign.lua').read_text()
    if web:
        template = template.replace('bit and bit.band', 'flags and flags.band')
    if template.count('-- INSERT GAME MODULES') != 1:
        raise ValueError('Missing game module insertion point')
    return template.replace('-- INSERT GAME MODULES', '\n'.join(chunks)).encode()


def parse(text, isolated):
    records = {}
    for line in text.splitlines():
        key, *fields = line.split('\t')
        if key == 'ERROR':
            raise ValueError('Campaign failed: ' + ' '.join(fields)[:200])
        if key not in ('SAVE', 'VERSION', 'ENGINE', 'PHASES', 'CHECKPOINTS', 'FINISHED'):
            continue
        if key in records or not fields or not fields[0] or 'FINISHED' in records:
            raise ValueError(f'Invalid {key} record')
        records[key] = fields
    if records.get('FINISHED') != ['1'] or records.get('CHECKPOINTS') != ['176', REFERENCE]:
        raise ValueError('Incomplete run or incorrect Shovey checkpoints')
    if len(records.get('SAVE', [])) != 1 or len(records.get('PHASES', [])) != 1:
        raise ValueError('Missing or malformed campaign records')
    path, = records['SAVE']
    if not isolated(path):
        raise ValueError('Unexpected save directory')
    line, = records['PHASES']
    if not re.fullmatch(r'replayed phases(?: [0-9]+\.[0-9]{6}){4}', line):
        raise ValueError('Invalid phase measurements')
    values = dict(zip(FIELDS, map(float, line.split()[2:]), strict=True))
    if any(not math.isfinite(value) or value < 0 for value in values.values()) or values['actions'] <= 0:
        raise ValueError('Invalid phase time')
    if records.get('VERSION', [])[:2] != ['11', '5'] or not records.get('ENGINE'):
        raise ValueError('Expected a LÖVE 11.5 participant with engine metadata')
    return dict(engine=records['ENGINE'], version=records['VERSION']), values


def snapshot(target):
    data = page_inputs.snapshot('love', target)
    files = data.pop('files')
    game = {name: run.sha256(run.APP / name) for name in game_sources()}
    names = ('campaign.lua', 'campaign_flags.lua', 'campaign_targets.py', 'phases.py', 'run.py')
    harness = {name: run.sha256(HERE / name) for name in names}
    return dict(data, source_files=len(files), sources_sha256=hashlib.sha256(
        json.dumps(files, sort_keys=True, separators=(',', ':')).encode()).hexdigest(), game=game, harness=harness)


def compare(args, folder):
    prepare = workloads.linux
    if args.platform == 'android':
        from love.android import prepare
    elif args.platform == 'web':
        from love.browser import prepare
    elif args.wine:
        from love.windows import prepare
    before = snapshot(args.platform)
    source = folder / 'main.lua'
    source.write_bytes(package(web=args.platform == 'web'))
    archive = folder / 'comparison.love'
    with zipfile.ZipFile(archive, 'x') as game:
        game.writestr(zipfile.ZipInfo('main.lua'), source.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    participants, samples = {}, {'zx': [], 'love': []}
    with prepare(folder, source, archive, args) as (details, files, launch):
        files.update({'main.lua': source, 'comparison.love': archive})
        hashes = {name: run.sha256(path) for name, path in files.items()}
        for pair in range(PAIRS):
            for side in (('zx', 'love') if pair % 2 == 0 else ('love', 'zx')):
                info, row = parse(*launch(side, pair))
                if participants.setdefault(side, info) != info:
                    raise ValueError('Player metadata changed')
                for key, path in files.items():
                    phases.verify_file(path, hashes[key])
                samples[side].append(row)
                print(pair + 1, side, row, flush=True)
    after = snapshot(args.platform)
    for key in ('sources_sha256', 'game', 'harness'):
        if before[key] != after[key]:
            raise ValueError(f'Changed campaign inputs: {key}')
    medians = {side: {name: median(row[name] for row in rows) for name in FIELDS}
               for side, rows in samples.items()}
    return dict(schema=1, measured=datetime.now(timezone.utc).isoformat(), **details,
                benchmark='Shovey Classic replay',
                lua_source='Lua 5.1 arithmetic' if args.platform == 'web' else 'original BitOp',
                boards=176, actions=25792, rows_sha256=REFERENCE,
                pairs=PAIRS, first_in_pair=['zx', 'love'] * 3 + ['zx'], participants=participants,
                samples_ms=samples, medians_ms=medians, artifacts=hashes, before=before, after=after)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--platform', choices=('linux', 'web', 'wine', 'android'), required=True)
    parser.add_argument('--serial')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.wine = args.platform == 'wine'
    if args.platform == 'android' and args.serial != 'ZE2223BQZT':
        parser.error('Specify the reserved Moto e6 play with --serial')
    if args.platform != 'android' and (os.getenv('HARMONY_DESKTOP_RECOVERY') != '0' or not os.getenv('DISPLAY')):
        parser.error('Use tools/private-display')
    if args.output.exists() or not args.output.parent.is_dir():
        parser.error('Use a new output file in an existing directory')
    # Android resolves the owning project and build lock from the Lua entry.
    parent = None
    if args.platform == 'android':
        parent = run.ROOT / 'build'
        parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='campaign-target-', dir=parent) as scratch:
        report = compare(args, Path(scratch))
    with args.output.open('x') as stream:
        json.dump(report, stream, indent=2, allow_nan=False)
        stream.write('\n')
    print(report['medians_ms'])


if __name__ == '__main__':
    main()
