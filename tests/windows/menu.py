"""Right clicks give the menus that browsers give on Windows: tests/windows/menu.c."""
from pathlib import Path


def run_menu_tests(compiler, build_dir, work, cc, path, run):
    folder = work / 'menu'
    folder.mkdir()
    here = Path(__file__).parent
    image, driver = folder / 'menu.zx', folder / 'menu.exe'
    run(compiler, 'build', path(here / 'menu.tsx'), '-o', path(image))
    run(cc, '-Wall', '-Wextra', '-municode', path(here / 'menu.c'), '-o', path(driver), '-lgdi32')
    print(run(driver, path(build_dir / 'ziran-run.exe'), path(image)).strip().split('\n')[-1])


def run_wine_menu_tests():
    """Run with python3 tests/windows/menu.py after building ziran-run.exe."""
    import os
    import subprocess
    import tempfile

    root = Path(__file__).resolve().parents[2]
    runner = root / 'build' / 'ziran-run.exe'
    with tempfile.TemporaryDirectory(prefix='ziran-menu-') as scratch:
        work = Path(scratch)
        image, driver = work / 'menu.zx', work / 'menu.exe'
        subprocess.run([root / 'ziran', 'build', 'tests/windows/menu.tsx', '-o', image],
                       cwd=root, check=True)
        subprocess.run(['x86_64-w64-mingw32-gcc', '-Wall', '-Wextra', '-municode',
                        'tests/windows/menu.c', '-o', driver, '-lgdi32'], cwd=root, check=True)
        env = os.environ.copy()
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(key, None)
        env.update(HARMONY_DESKTOP_RECOVERY='0', WINEPREFIX=str(work / 'wine'),
                   WINEDEBUG='-all')
        try:
            subprocess.run(['xvfb-run', '-a', 'timeout', '240', 'wine', driver,
                            'Z:' + str(runner), 'Z:' + str(image)],
                           cwd=root, env=env, check=True)
        finally:
            subprocess.run(['wineserver', '-k'], env=env)
            subprocess.run(['wineserver', '-w'], env=env, timeout=30)


if __name__ == '__main__':
    run_wine_menu_tests()
