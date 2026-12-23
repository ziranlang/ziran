"""Build live framework pages from their downloadable sources."""

from html import escape
from string import Template

from site_gallery import ASSETS, ROOT, SITE, compile_preview, source_panel
from site_header import site_header

EXAMPLES = ROOT / 'examples/frameworks'
PALETTES = ('raylib', 'raygui')
DEMOS = {
    'raylib': ('raylib', 'Choose a swatch to mix deep blue and sea green. Each step blends the two colors with ColorLerp.'),
    'raygui': ('raygui', 'Choose a button state to inspect its base color. Each choice sets the raygui state and reads the matching style property.'),
    'three': ('Three.js', 'Click the stack to pause or resume its rotation. Each tile is a box mesh in the same group.'),
    'react': ('React', 'Vote for tea or coffee. Two state hooks track the votes and update the bar after each click.'),
    'love': ('LÖVE', 'Tap the scene to reverse the orbits. Each planet moves by the time elapsed between frames.'),
    'xterm': ('xterm.js', 'Click the terminal to type. Try Colors for ANSI text or History to fill the scrollback, then scroll up to read earlier lines.'),
    'marked': ('Marked', 'Edit the Markdown to see its HTML. Switch between block and inline parsing, or toggle GitHub Flavored Markdown (GFM).'),
}
NOTICES = {
    'raylib': (ROOT / 'modules/raylib/LICENSE', ROOT / 'modules/raylib/RAYLIB-LICENSE',
               ROOT / 'modules/raylib/PAR-SHAPES-LICENSE'),
    'raygui': (ROOT / 'modules/raylib/LICENSE', ROOT / 'modules/raylib/RAYLIB-LICENSE',
               ROOT / 'modules/raylib/PAR-SHAPES-LICENSE', ROOT / 'modules/raylib/RAYGUI-LICENSE'),
    'three': (ROOT / 'modules/three/THREE-LICENSE',),
    'love': (ROOT / 'modules/love/LICENSE', ROOT / 'modules/love/assets/fonts/LICENSE-Vera.txt',
             ASSETS / 'framework-runtime/love-ts-gallery-native-theora-licenses.txt'),
    'marked': (ROOT / 'modules/marked/MARKED-LICENSE.txt',),
    'xterm': (ROOT / 'modules/terminal/xterm/LICENSE', ROOT / 'modules/terminal/vendor/libvterm/LICENSE',
              ROOT / 'modules/text/UNICODE-LICENSE.txt'),
}
GALLERIES = {'mui': ('MUI', '/mui#showcase'), 'cui': ('CUI', '/cui/playground')}
FRAMEWORKS = {name: (label, f'/examples/{name}') for name, (label, _) in DEMOS.items()}
FRAMEWORKS.update(GALLERIES)


def build_example(name):
    label, note = DEMOS[name]
    if name in PALETTES:
        folder = ROOT / 'examples' / name
        languages = {'tsx': 'ts', 'js': 'js', 'c': 'c', 'lua': 'lua', 'java': 'java', 'py': 'py'}
        files = {key: 'Sample.java' if ext == 'java' else f'sample.{ext}' for key, ext in languages.items()}
        sources = {key: (folder / filename).read_text() for key, filename in files.items()}
        runtimes = {key: compile_preview(f'{name}-{ext}', folder / f'{ext}.tsx', group='framework')
                    for key, ext in languages.items()}
        panel = source_panel('', sources['tsx'], sources, runtimes=runtimes, filenames=files)
        instructions = (f'Save <code><span id="entry-file"></span></code> in the SDK’s '
                        f'<a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/examples/{name}">examples/{name}/</a> '
                        f'folder. Run the launcher matching the file extension, for example '
                        f'<code>./ziran run examples/{name}/py.tsx</code> for Python.')
    else:
        extension = 'ts' if name == 'love' else 'tsx'
        entries = {key: EXAMPLES / f'{name}.{ext}' for key, ext in
                   [('tsx', extension), ('js', 'js' if name == 'love' else 'jsx'), ('c', 'c'), ('lua', 'lua')]}
        runtimes = {key: compile_preview(f'{name}-{entry.suffix[1:]}', entry, group='framework')
                    for key, entry in entries.items()}
        sources = {key: entry.read_text() for key, entry in entries.items()}
        panel = source_panel('', sources['tsx'], sources, runtimes=runtimes, extension=extension)
        instructions = ('Save this file in <code>examples/my-demo/</code> in the Ziran SDK and run '
                        '<code>./ziran run examples/my-demo/<span id="entry-file"></span></code>.')
    nav = []
    for slug, (title, url) in FRAMEWORKS.items():
        current = ' aria-current="page"' if name == slug else ''
        nav.append(f'<a href="{url}"{current}>{title}</a>')
    licenses = ''
    if name in NOTICES:
        filename = f'{name}-licenses.txt'
        (ASSETS / 'framework-runtime' / filename).write_text('\n\n'.join(p.read_text() for p in NOTICES[name]))
        licenses = f'<a href="/assets/framework-runtime/{filename}">Licenses</a>'
    page = Template((ROOT / 'scripts/framework.html').read_text())
    html = page.substitute(header=site_header(f'/examples/{name}'), navigation='\n'.join(nav),
                           name=name, label=label, note=escape(note), runtime=runtimes['tsx'],
                           panel=panel, licenses=licenses, instructions=instructions)
    (SITE / 'examples').mkdir(exist_ok=True)
    (SITE / f'examples/{name}.html').write_text(html)
    print(f'Built {label} live example with {len(sources)} languages')


def build():
    for name in DEMOS:
        build_example(name)


if __name__ == '__main__':
    build()
