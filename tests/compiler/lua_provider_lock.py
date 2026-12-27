"""Check Lua native lowering with SDK, empty and independently pinned providers."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def build(source, image):
    subprocess.run([ROOT / 'ziran', 'build', source, '-o', image], check=True, cwd=source.parent)
    subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True)
    return image.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shovey', type=Path, help='Installed Shovey checkout with its own lock')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='lua-provider-lock-') as temporary:
        folder = Path(temporary)
        source = folder / 'main.lua'
        source.write_text('function love.load() print(table.concat({"a", "b"})) end\n')
        sdk = build(source, folder / 'sdk.zx')
        assert b'love.open' in sdk and b'love.denseTable' in sdk
        (folder / 'ziran.toml').write_text('[dependencies]\n')
        subprocess.run([ROOT / 'ziran', 'update'], cwd=folder, check=True)
        locked = build(source, folder / 'empty.zx')
        assert b'love.open' not in locked and b'love.denseTable' not in locked
        if args.shovey:
            project = args.shovey.resolve()
            lock = json.loads((project / 'ziran.lock').read_text())
            revision = lock['packages']['ziran/love']['commit']
            provider = json.loads(subprocess.check_output(
                ['git', '-C', ROOT / 'modules/love', 'show', revision + ':native.json']))['lua']
            player = build(project / 'tests/web_player_probe.lua', folder / 'player.zx')
            assert provider['open'].encode() in player
            current = json.loads((ROOT / 'modules/love/native.json').read_text())['lua']
            for key, value in current.items():
                if isinstance(value, str) and key not in provider:
                    assert value.encode() not in player, value
            print('PASS locked player', revision)


if __name__ == '__main__':
    main()
