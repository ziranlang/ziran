"""Right clicks give the menus that browsers give on Windows: tests/windows/menu.c."""
from pathlib import Path


def run_menu_tests(compiler, build_dir, work, cc, path, run):
    folder = work / 'menu'
    folder.mkdir()
    here = Path(__file__).parent
    image, driver = folder / 'menu.zx', folder / 'menu.exe'
    run(compiler, 'build', path(here / 'menu.tsx'), '-o', path(image))
    run(cc, '-Wall', '-Wextra', '-municode', path(here / 'menu.c'), '-o', path(driver))
    print(run(driver, path(build_dir / 'ziran-run.exe'), path(image)).strip().split('\n')[-1])
