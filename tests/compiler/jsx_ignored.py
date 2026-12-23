#!/usr/bin/env python3
"""A tag names each property that its component accepts without effect, once."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
REACT = ROOT / 'modules/react'
LIBRARY = '''export type JSXIgnored = { Field: Common | "color"; Other: "size" };
type Common = "hint" | "label";
type Props = { hint?: string; color?: string; size?: number };
export function Field(props: Props) {
  return <p>{props.size}</p>;
}
export const Moving = { Field };
'''
PAGE = '''import { Field as Input } from "FROM";
const more = { hint: "a" };
export default () => (
  <window>
    <Input size={1} />
    <Input
      hint="a"
      color="red"
    />
    <Input hint="b" {...more} />
  </window>
);
'''
MEMBERS = '''import * as All from "FROM";
import { Moving } from "FROM";
export default () => (
  <window>
    <All.Field size={1} hint="a" />
    <Moving.Field color="red" hint="b" />
  </window>
);
'''


def compile(folder, *command):
    result = subprocess.run([ROOT / 'build/ziran-compile', *command], cwd=folder,
                            env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                            capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    return re.findall(r'(\d+:\d+): warning: (.*)', result.stderr)


with tempfile.TemporaryDirectory(prefix='ziran-jsx-ignored-') as directory:
    folder = Path(directory)
    (folder / 'library.tsx').write_text(LIBRARY)
    expected = [('7:7', 'hint has no effect on Field yet'),
                ('8:7', 'color has no effect on Field yet')]
    compile(folder, 'build', 'library.tsx', '-o', 'image.zx')
    for name in ('./library', './image.zx'):
        (folder / 'page.tsx').write_text(PAGE.replace('FROM', name))
        found = compile(folder, 'check', 'page.tsx')
        assert found == expected, (name, found)
        (folder / 'page.tsx').write_text(MEMBERS.replace('FROM', name))
        found = compile(folder, 'check', 'page.tsx')
        assert found == [('5:25', 'hint has no effect on Field yet'),
                         ('6:19', 'color has no effect on Field yet')], (name, found)

# A property that the React module reads has an effect, so the list may not name it.
listed = set(re.findall(r'\\"([\w-]+)\\"', (REACT / 'native_ignored.h').read_text()))
code = ''.join(path.read_text() for path in REACT.glob('native*.[ch]')
               if path.name not in ('native_ignored.h', 'native_types.h'))
read = {name for name in listed if f'"{name}"' in code.replace('\\"', "'")}
# Scroll views follow this one, text fields don't yet.
read -= {'scrollEnabled'}
assert listed and not read, sorted(read)
print('PASS properties without effect are named once, also from an image')
