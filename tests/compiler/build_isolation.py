#!/usr/bin/env python3
"""A stopped or simultaneous build never changes the program of another build."""
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
# Pauses one build step, chosen by a word on its command line, and leaves a mark.
SLOW_TOOL = """#!/bin/sh
for argument in "$@"; do
  if [ "$argument" = "$SLOW_WORD" ]; then
    touch "$SLOW_MARK"
    sleep "$SLOW_SECONDS"
  fi
done
exec {tool} "$@"
"""


def tools_in(folder):
    """The processes which still have an argument inside the folder."""
    found = []
    for entry in Path('/proc').iterdir():
        if entry.name.isdigit() and int(entry.name) != os.getpid():
            try:
                line = (entry / 'cmdline').read_bytes()
            except OSError:
                continue
            if os.fsencode(folder) in line:
                found.append(entry.name)
    return found


def wait_until(condition, seconds, message):
    end = time.monotonic() + seconds
    while not condition():
        assert time.monotonic() < end, message
        time.sleep(0.05)


class Project:
    def __init__(self, work):
        self.work = work
        (work / 'ziran.toml').write_text('name = "build-isolation"\n')
        # The slow tools below must not replace the compiled parts of the SDK.
        self.sdk = work / 'sdk'
        self.environment = dict(os.environ, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(self.sdk),
                                XDG_CACHE_HOME=str(work / 'cache'))
        for name, tool in (('clang', 'ZIRAN_CLANG'), ('cc', 'CC')):
            path = work / name
            path.write_text(SLOW_TOOL.replace('{tool}', shutil.which(name)))
            path.chmod(0o755)
            self.environment[tool] = str(path)
        for name in ('a', 'b'):
            (work / name).mkdir()
            self.write(name, f'program {name}')

    def write(self, name, text):
        """A program that prints TEXT. A build of an unchanged program links nothing."""
        (self.work / name / 'main.lua').write_text(f'print("{text}")\n')

    def start(self, name, target='native', output=None, slow=None, seconds=60):
        environment = dict(self.environment)
        if slow:
            environment.update(SLOW_WORD=slow, SLOW_SECONDS=str(seconds),
                               SLOW_MARK=str(self.work / f'{name}.mark'))
        return subprocess.Popen(
            [COMPILER, 'build', self.work / name / 'main.lua', '--target', target,
             '-o', output or self.work / name / 'app'],
            env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def finish(self, build):
        text, _ = build.communicate(timeout=300)
        assert build.returncode == 0, text

    def run(self, program):
        return subprocess.check_output([program], text=True, timeout=30).strip()

    def scratch(self):
        return list(self.sdk.glob('work/build-*'))

    def stop(self, slow, how):
        """Stop a build of program a, changed since the last one, in a build step."""
        mark = self.work / 'a.mark'
        mark.unlink(missing_ok=True)
        self.write('a', f'stopped at {slow} by {how.name}')
        build = self.start('a', slow=slow)
        wait_until(mark.exists, 120, f'the build never reached {slow}')
        build.send_signal(how)
        # Not communicate(): a surviving tool would hold the pipe open.
        build.wait(timeout=30)
        build.stdout.close()
        self.write('a', 'program a')


def native(project):
    for name in ('a', 'b'):
        project.finish(project.start(name))
        assert project.run(project.work / name / 'app') == f'program {name}'
    assert not project.scratch(), 'a finished build left its folder'
    # -r writes app.o, -lm occurs only in the final link.
    for slow in ('-r', '-lm'):
        for how in (signal.SIGKILL, signal.SIGTERM, signal.SIGINT):
            project.stop(slow, how)
            left = project.scratch()
            wait_until(lambda: not any(map(tools_in, left)), 20,
                       f'build tools survived {how.name}')
            project.finish(project.start('b'))
            assert project.run(project.work / 'b/app') == 'program b', (slow, how)
            assert project.run(project.work / 'a/app') == 'program a', (slow, how)
            assert left and not project.scratch(), 'a stopped build left its folder'


def living_build_keeps_its_folder(project):
    mark = project.work / 'a.mark'
    mark.unlink(missing_ok=True)
    project.write('a', 'program a, changed')
    slow = project.start('a', slow='-lm', seconds=15)
    wait_until(mark.exists, 120, 'the slow build never reached its link')
    folder = project.scratch()
    project.finish(project.start('b'))
    assert project.run(project.work / 'b/app') == 'program b'
    assert slow.poll() is None and project.scratch() == folder
    project.finish(slow)
    assert project.run(project.work / 'a/app') == 'program a, changed'
    project.write('a', 'program a')


def images_stay_whole(project):
    """A reader finds a finished image while builds keep replacing it."""
    image = project.work / 'b/app.zx'
    project.finish(project.start('b', 'zx', image))
    whole = image.read_bytes()
    link = project.work / 'b/link.zx'
    link.symlink_to(image)
    image.chmod(0o640)
    builds = [project.start('b', 'zx', output) for output in (image, link, image)]
    reads = 0
    while any(build.poll() is None for build in builds):
        assert image.read_bytes() == whole
        reads += 1
    for build in builds:
        project.finish(build)
    assert reads and link.is_symlink() and image.stat().st_mode & 0o777 == 0o640
    plain = project.work / 'b/plain'
    plain.write_text('')
    created = project.work / 'b/new.zx'
    project.finish(project.start('b', 'zx', created))
    assert created.stat().st_mode == plain.stat().st_mode
    names = sorted(path.name for path in image.parent.glob('*.zx*'))
    assert names == ['app.zx', 'link.zx', 'new.zx'], names


def together(project):
    """Different programs, and one program twice, for each target."""
    web = project.work / 'web'
    builds = [project.start(name) for name in ('a', 'b', 'a', 'b')]
    builds += [project.start('a', 'zx', project.work / 'a/app.zx') for _ in range(2)]
    if shutil.which('node') and (ROOT / 'node_modules').exists():
        builds += [project.start('a', 'web', web / 'app') for _ in range(2)]
    for build in builds:
        project.finish(build)
    for name in ('a', 'b'):
        assert project.run(project.work / name / 'app') == f'program {name}'
    image = project.work / 'a/app.zx'
    again = project.work / 'a/again.zx'
    project.finish(project.start('a', 'zx', again))
    assert image.read_bytes() == again.read_bytes()
    if web.exists():
        assert (web / 'app-web.zx').read_bytes() and (web / 'app.html').read_bytes()
    assert not project.scratch()


def main():
    # A test started in the background may have inherited that SIGINT does nothing.
    signal.signal(signal.SIGINT, signal.default_int_handler)
    with tempfile.TemporaryDirectory(prefix='isolation-') as directory:
        project = Project(Path(directory))
        native(project)
        living_build_keeps_its_folder(project)
        images_stay_whole(project)
        together(project)
    print('PASS build isolation: builds stopped by SIGKILL, SIGTERM and SIGINT, '
          'builds at the same time, native, ZX and web')


if __name__ == '__main__':
    main()
