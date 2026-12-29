"""Components hand their properties to the right element, and a Text tells of presses.

What React Native 0.88 does: `id` wins over `nativeID`, `src` over `source`, the picture
of an ImageBackground gets its properties, and a Text answers to presses only when it has
onPress, onLongPress or onStartShouldSetResponder.
"""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
WANTED = """View id: div id=one
View nativeID,id: div id=one
View tabIndex: div tabIndex=0
View tabIndex,focusable: div tabIndex=-1
View focusable: div tabIndex=0
Image source: img src=[object Object]
Image source,src: img src=[object Object]
ImageBackground source,id,alt: img id=hill aria-label=Hill src=[object Object]
ActivityIndicator id,accessibilityLabel: div id=busy role=progressbar aria-label=Loading
ProgressBarAndroid styleAttr,indeterminate,progress,id: div id=bar role=progressbar aria-valuenow=25
Text onPress: span role=link
Text onPress,role: span role=button
without feedback: outer function
native feedback: outer function
tap: press
hold: long
disabled: 
in and out: in press out
without a press: 
responder: asked grant release
refused: 
done
"""

program = subprocess.Popen(
    ['timeout', '120', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
     'modules/react/tests/passed-on.tsx'],
    cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, text=True,
    stdout=subprocess.PIPE)
found = ''
for line in program.stdout:
    found += line
    if line == 'done\n':
        break
program.terminate()
program.wait(20)
assert found == WANTED, found
print('PASS properties: names, focus, pictures and indicators; presses of a Text')
