#!/usr/bin/env python3
"""Check native page rectangles. Compare to a live reference with --chromium."""
from js_json_adapter import ROOT, compare, run
import sys
import json

FIXTURE = 'tests/zx-image/page_rects.js'


def chromium():
    source = (ROOT / FIXTURE).read_text().replace('import { print } from "ziran";',
                                                 'const print = line => lines.push(line);')
    source = source.replace('export function main', 'function main')
    output = run('tools/private-app', 'node', '--input-type=module', '--eval', '''
import { chromium } from 'playwright-core';
const browser = await chromium.launch({executablePath: '/usr/bin/chromium'});
try {
  const page = await browser.newPage();
  const result = await page.evaluate(() => {
    const lines = [];
    ''' + source + '''
    main();
    return lines;
  });
  console.log('RECTS=' + JSON.stringify(result));
} finally {
  await browser.close();
}
''')
    line = next(line for line in output.splitlines() if line.startswith('RECTS='))
    return '\n'.join(json.loads(line[6:])) + '\n'


# Captured in isolated Chromium. The regular package check needs no browser.
EXPECTED = '''function|function
true|true|false|true
true|true|[object DOMRect]|[object DOMRectReadOnly]
true|true
0|0|0|0|0|0|0|0
5|8|-10|-2.5|5.5|5|8|-5
4.5|-3|-8|5|-3|4.5|2|-3.5
0|{"x":4.5,"y":-3,"width":-8,"height":5,"top":-3,"right":4.5,"bottom":2,"left":-3.5}|{"x":5,"y":8,"width":-10,"height":-2.5,"top":5.5,"right":5,"bottom":8,"left":-5}
5|8|12|-2.5|5.5|17|8|5
5|8|-10|-2.5|5.5|5|8|-5
true|true|false
1|0|0|1|0|1|1|1
0|0|2|1|0|2|1|0
0|0|0|0|0|0|0|0
1|2|NaN|Infinity|2|NaN|Infinity|NaN
x|function|function|true|true
x|function|undefined|true|true
right|function|undefined|true|true
5|-3
dictionary|TypeError
receiver|TypeError
DOMRect|DOMRectReadOnly|0|fromRect|0
call|TypeError
static|TypeError
bigint|TypeError
3|4|2|1|4|5|5|3
height,width,x,y
true|true|1|true|true|true|true
true|false|true
15|20|30|40|20|45|60|15
15|20|30|40|20|45|60|15
29|27|45
30|30|80
true|0
0|0|0|0|0|0|0|0
60|68|33|17
true|3|93
3|0
3|6|26|33|52|78
190|220|3|0
209
0|0
'''

if __name__ == '__main__':
    if '--chromium' in sys.argv:
        compare('Chromium DOMRect reference', chromium(), EXPECTED)
    compare('native DOMRect', run('build/ziran-compile', 'run', FIXTURE), EXPECTED)
    print(f'PASS page rectangles ({len(EXPECTED.splitlines())} checks)')
