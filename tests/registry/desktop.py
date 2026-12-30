"""Run with python3 tests/registry/desktop.py. Uses a private XDG tree."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from PIL import Image

sdk = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    env = dict(os.environ, HOME=tmp, XDG_DATA_HOME=str(root / 'data'),
               ZIRAN_ICON_THEME='Adwaita')
    manifest = root / 'ziran.toml'
    manifest.write_text('[app]\nid="probe"\n[package]\nicon="art.png"\n')
    Image.new('RGBA', (32, 32), (123, 45, 67, 128)).save(root / 'art.png')
    command = [sys.executable, sdk / 'tools/linux-desktop.py', manifest]
    subprocess.run(command, env=env, check=True)
    apps = root / 'data/applications'
    entry, = apps.glob('*.desktop')
    original = entry.read_text()
    assert 'StartupWMClass=probe\n' in original and 'Icon=probe\n' in original
    assert f'Exec="{sdk}/tools/open-app" probe\n' in original
    action = '[Desktop Action New]\nName=New\nIcon=other\nExec=other\n'
    entry.write_text(original.replace('Icon=probe\n', 'Name[fr]=Essai\n') + action)
    unrelated = apps / 'probe.desktop'
    unrelated.write_text('[Desktop Entry]\nExec=other\n')
    actions_only = apps / 'actions-only.desktop'
    other = '[Desktop Entry]\nName=Other\n[Desktop Action Probe]\n' + next(
        line for line in original.splitlines(True) if line.startswith('Exec='))
    actions_only.write_text(other)
    for _ in range(2):
        subprocess.run(command, env=env, check=True)
    assert actions_only.read_text() == other
    assert entry.read_text().endswith(action)
    assert 'Name[fr]=Essai\n' in entry.read_text()
    assert entry.read_text().count('Icon=probe\n') == 1
    assert unrelated.read_text() == '[Desktop Entry]\nExec=other\n'
    for n in (16, 32, 48, 64, 128, 256, 512):
        with Image.open(root / f'data/icons/hicolor/{n}x{n}/apps/probe.png') as image:
            assert image.size == (n, n) and image.getpixel((0, 0))[3] == 128

    manifest.write_text('[app]\nid="plain"\n')
    missing = subprocess.run(command, env=env, capture_output=True, text=True)
    assert missing.returncode and 'supply [desktop].icon' in missing.stderr
    assert not (apps / 'org.ziran_lang.plain.desktop').exists()
    manifest.write_text('[app]\nid="plain"\n[desktop]\nicon="system-file-manager"\n')
    binary = root / '.local/bin/plain'
    binary.parent.mkdir(parents=True)
    binary.touch()
    native = apps / 'plain.desktop'
    main = f'[Desktop Entry]\nName=Plain\nExec="{binary}" %f\n'
    native.write_text(main + 'Icon=plain\n' + action)
    subprocess.run([*command[:-1], '--check', manifest], env=env, check=True)
    assert native.read_text() == main + 'Icon=plain\n' + action
    for _ in range(2):
        subprocess.run([*command[:-1], "--native", manifest], env=env, check=True)
    assert native.read_text() == main + 'Icon=system-file-manager\nStartupWMClass=plain\n' + action
    assert not (apps / 'org.ziran_lang.plain.desktop').exists()
    # Only explicitly selected standalone installs can use existing native entries.
    helper = root / '.local/libexec/ziran-sdl-icon' / ('a' * 64)
    native.write_text(f'[Desktop Entry]\nName=Plain\nExec="{helper}" "old.png" "{binary}"\n'
                      'Icon=org.ziran_lang.capybara\n' + action)
    update = [*command[:-1], '--native-theme', 'plain', 'utilities-terminal']
    for _ in range(2):
        subprocess.run(update, env=env, check=True)
    artwork = root / 'data/icons/hicolor/512x512/apps/plain.png'
    assert f'Exec="{helper}" "{artwork}" "{binary}"\n' in native.read_text()
    assert 'Icon=utilities-terminal\n' in native.read_text() and native.read_text().endswith(action)
    native.write_text('[Desktop Entry]\nExec=other %f\n' + action)
    before = native.read_bytes(), artwork.read_bytes()
    rejected = subprocess.run(update, env=env, capture_output=True, text=True)
    assert rejected.returncode and 'preserving unrelated launcher' in rejected.stderr
    assert before == (native.read_bytes(), artwork.read_bytes())
    runner = apps / 'org.ziran_lang.zx.desktop'
    old = root / 'data/ziran/bootstrap/build/bin/zx'
    runner.write_text(f'# retained\n[Desktop Entry]\nExec={old} %f\nTryExec={old}\n' + action)
    subprocess.run([*command[:-1], '--mascot'], env=env, check=True)
    theme = root / 'data/icons/hicolor'
    expected = (theme / '512x512/apps/org.ziran_lang.zx.png').read_bytes()
    assert (theme / '512x512/apps/plain.png').read_bytes() != expected
    assert (theme / '512x512/mimetypes/application-x-ziran-bundle.png').read_bytes() == expected
    assert (theme / '22x22/apps/org.ziran_lang.zx.png').is_file()
    assert 'StartupWMClass=org.ziran_lang.zx\n' in runner.read_text()
    assert f'TryExec={sdk}/ziran\n' in runner.read_text()
    assert ' run %f\n' in runner.read_text()
    assert runner.read_text().startswith('# retained\n') and runner.read_text().endswith(action)

    foreign = f'[Desktop Entry]\nExec=other\n[Desktop Action Old]\nExec={old} %f\n'
    runner.write_text(foreign)
    subprocess.run([*command[:-1], '--mascot'], env=env, check=True)
    assert runner.read_text() == foreign
