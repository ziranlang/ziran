#!/usr/bin/env python3
"""Compare native HTMLFormElement property access with Chromium's results."""
from js_json_adapter import compare, run

EXPECTED = '''6|6|true|true|true|true|other|true|true|img
true|true|true|true|false|0,1,2,3,4,5
true|2|x|true
y|false|true
1|true|y
true|true|true|true
true|true|5
true|true|4|2
true|true|3
true|true|true|true|true|true|true|true|true
true|true|0,1,2,3,4,5,6,7,8
3|z|button
0|0|true|function|true
true|2|img|3|true|true
true|true|2
true|true
true|false|false|true|true|false
3|true|3
2|2|true
'''

if __name__ == '__main__':
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_form_controls.ts')
    compare('form controls', output, EXPECTED)
    print('PASS form controls')
