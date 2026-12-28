"""Repeat Sleep's screen instrumentation tests on a phone through its accessibility tree.

python3 -B tests/android/sleep-screens.py SERIAL PACKAGE [case ...]

The Compose test rule needs the app's own Compose nodes, so src/androidTest cannot attach
to a ZX app. The same steps here run against any build of Sleep: run them on the Gradle
build as well to check the driver. Every case CLEARS THE DATA of PACKAGE first, so give
it an installation made for testing. Hold the phone's lock while this runs.
For tracking and relaxation use sh tests/android/sleep-snapshot/check.sh SERIAL PACKAGE [case ...]
so that constantly refreshing controls can be read without waiting for the UI to idle.
"""
import json
import re
import subprocess
import sys
import time
from types import SimpleNamespace
import xml.etree.ElementTree as ElementTree

ORIGINAL = {'xyz.waozi.sleep', 'xyz.waozi.sleep.debug'}
STRIPES = {'green, white, red': ('Italy', 'Hungary'), 'blue, white, red': ('France',),
           'green, white, orange': ('Ireland',), 'black, yellow, red': ('Belgium',),
           'black, red, yellow': ('Germany',), 'red, white, blue': ('Netherlands',),
           'red, white, red': ('Austria',), 'red, white, green': ('Hungary',),
           'white, green, red': ('Bulgaria',), 'blue, black, white': ('Estonia',),
           'blue, yellow, red': ('Romania',), 'yellow, green, red': ('Lithuania',)}


class Phone:
    def __init__(self, serial, package, live=False):
        self.live = live
        self.animating = False
        self.serial, self.package = serial, package

    def adb(self, *args):
        return subprocess.run(['adb', '-s', self.serial, *args], capture_output=True, text=True,
                              timeout=90, check=True).stdout

    def shell(self, *args):
        return self.adb('shell', *args)

    def nodes(self):
        if self.live and self.animating:
            for _ in range(5):
                output = self.shell('am', 'instrument', '-w', '-e', 'target', self.package,
                                    'org.ziranlang.sleep.snapshot/.Snapshot')
                for line in output.splitlines():
                    if line.startswith('INSTRUMENTATION_RESULT: rows='):
                        rows = json.loads(line.split('=', 1)[1])
                        if rows:
                            return [SimpleNamespace(label=label, box=box) for label, *box in rows]
                time.sleep(.5)
            raise AssertionError('no live Sleep accessibility tree')
        for _ in range(25):
            self.shell('uiautomator dump /sdcard/sleep-screens.xml >/dev/null 2>&1; true')
            text = self.shell('cat /sdcard/sleep-screens.xml 2>/dev/null; rm -f /sdcard/sleep-screens.xml')
            if '<hierarchy' in text:
                found = []
                for node in ElementTree.fromstring(text).iter('node'):
                    label = node.get('text') or node.get('content-desc')
                    box = [int(part) for part in re.findall(r'\d+', node.get('bounds'))]
                    if label and box[3] > box[1]:
                        found.append(SimpleNamespace(label=label, box=box))
                return found
        raise AssertionError('no accessibility tree')

    def all(self, pattern):
        return [node for node in self.nodes() if re.search(pattern, node.label)]

    def see(self, pattern, wait=12):
        end = time.time() + wait
        while True:
            found = self.all(pattern)
            if found:
                return found[-1]
            if time.time() > end:
                raise AssertionError(f'{pattern} is not on screen: {[n.label for n in self.nodes()]}')

    def gone(self, pattern, wait=8):
        end = time.time() + wait
        while self.all(pattern):
            if time.time() > end:
                raise AssertionError(f'{pattern} is still on screen')

    def press(self, node, pause=.7):
        left, top, right, bottom = node.box
        self.shell('input', 'tap', str((left + right) // 2), str((top + bottom) // 2))
        time.sleep(pause)

    def tap(self, pattern, wait=12):
        self.press(self.see(pattern, wait))

    def reach(self, pattern, up=False, tries=20, below=1240):
        """Scroll to PATTERN and keep it clear of the bars that cover the list."""
        for _ in range(tries):
            nodes = self.nodes()
            for node in nodes:
                # Only the tap point needs to clear the lower bar. The last
                # note field ends at y=1245 and cannot scroll any farther.
                edge = (node.box[1] + node.box[3]) // 2 if self.live else node.box[3]
                if re.search(pattern, node.label) and 230 < node.box[1] and edge < below:
                    return node
            ends = (600, 1000) if up else (1000, 600)
            self.shell('input', 'swipe', '140', str(ends[0]), '140', str(ends[1]), '500')
            time.sleep(1)
        raise AssertionError(f'{pattern} unreachable, last rows: {[(n.label, n.box) for n in nodes[-12:]]}')

    def type(self, text):
        self.shell('input', 'text', text.replace(' ', '%s'))
        time.sleep(.8)

    def hide_keyboard(self):
        if 'mInputShown=true' in self.shell('dumpsys', 'input_method'):
            self.back()

    def back(self):
        self.shell('input', 'keyevent', '4')
        time.sleep(1)

    def tab(self, name):
        found = [node for node in self.nodes() if node.label == name]
        self.press(max(found, key=lambda node: node.box[1]), 1.5)

    def open(self, *extra):
        extra = extra or ('-a', 'android.intent.action.MAIN')
        self.shell('am', 'start', '-W', '-n', f'{self.package}/xyz.waozi.sleep.MainActivity', *extra)
        self.see('^Settings$|^Cancel$', 30)
        time.sleep(1)

    def turn(self):
        """Recreate the activity as Android does when the phone turns."""
        for rotation in '10':
            self.shell('settings', 'put', 'system', 'user_rotation', rotation)
            time.sleep(4)

    def editor(self):
        self.tab('Alarms')
        self.tap('Add alarm')
        self.see('^New alarm$')

    def switch(self, label, title=None):
        """Turn on the switch in the row of LABEL."""
        row = self.reach(label)
        self.shell('input', 'tap', '551', str((row.box[1] + row.box[3]) // 2))
        time.sleep(1)

    def practice(self, kind):
        self.editor()
        self.switch('^Wake-up challenge$')
        self.press(self.reach(f'^{kind}$'), 1.5)
        # At maximum scroll the last label ends at y=1282 on the Moto.
        # Keep it above the dialog actions, which start below y=1320.
        self.press(self.reach(f'^Try {kind} challenge$', below=1320), 2)
        self.see(f'^Practice · {kind}$')


def backup_details(p):
    p.tab('Settings')
    p.tap('^Search settings$')
    p.type('Sleep log backups')
    p.hide_keyboard()
    p.see('^Sleep log backup$')
    p.see('^Restore$')
    p.see('^Export$')
    assert not p.all('Backups exclude dreams|Plees Tracker')
    p.press(p.reach('^Import from another app$'))
    p.reach('^Sleep as Android · CSV or ZIP$')
    p.reach('^Plees Tracker · CSV$')
    p.press(p.reach('^Hide import options$'))
    p.press(p.reach('^What’s included'))
    p.reach('Restore skips overlapping nights')


def tabs_keep_place(p):
    p.tab('Settings')
    # Landscape shows only the top of the same place.
    p.reach('^Hue sunrise$', below=600)
    p.tab('Alarms')
    p.see('Add alarm')
    p.tab('Settings')
    p.see('^Hue sunrise$')
    p.turn()
    p.see('^Hue sunrise$')
    p.tab('Settings')
    p.see('^Search settings$')


def back_closes_search(p):
    p.tab('Sleep log')
    p.tap('^Search sleep log$')
    p.see('Notes, tags or')
    p.tab('Settings')
    p.back()
    p.see('Start sleep')
    p.tab('Sleep log')
    p.see('Notes, tags or')
    p.back()
    p.gone('Notes, tags or')
    p.see('^Search sleep log$')


def browse_and_search(p):
    for name in ['Tonight', 'Alarms', 'Sleep log', 'Relax', 'Settings']:
        p.tab(name)
    p.tap('^Search settings$')
    p.type('hue')
    p.hide_keyboard()
    p.see('^Hue sunrise$')
    assert not p.all('^Bedtime reminder$')
    p.tap('^Clear settings search$')
    p.tap('^Search settings$')
    p.type('bluetooth')
    p.hide_keyboard()
    p.see('^Overnight heart rate$')
    assert not p.all('^Hue sunrise$')
    p.tap('^Clear settings search$')
    p.hide_keyboard()
    p.see('^Bedtime reminder$')


def odd_symbol(p):
    p.practice('Odd one out')

    def symbol(count):
        labels = [node for node in p.nodes() if re.fullmatch('[68MWEFPQ35HN]', node.label)]
        texts = [node.label for node in labels]
        assert len(texts) == 9, texts
        p.press(next(node for node in labels if texts.count(node.label) == count))
    symbol(1)
    p.see('Find the different symbol · 2 of 3')
    symbol(8)
    p.see('Try again · Find the different symbol')
    for _ in range(3):
        symbol(1)
    p.see('^Challenge complete$')


def numbers(p):
    p.practice('Numbers')
    places = {node.label: node for node in p.nodes()}
    for number in '123456789':
        p.press(places[number], .3)
    p.see('^Challenge complete$')
    p.tap('^Try again$')
    p.see('^Tap 1 of 9$')
    p.tap('^Close$')
    p.gone('Practice · Numbers')
    p.see('^New alarm$')


def typed_math(p):
    p.practice('Typed math')
    text = p.see(' = \\?').label
    a, b, c = map(int, re.findall('[0-9]+', text))
    result = a // b - c if '÷' in text else (a - b) * c if '−' in text else \
        (a + b) * c if text[0] == '(' else a + b * c
    p.tap('^Enter the result$')
    p.type('0')
    assert not p.all('^Challenge complete$')
    p.shell('input', 'keyevent', '67')
    p.type(str(result))
    p.see('^Challenge complete$')


def emoji(p):
    p.practice('Emoji memory')
    symbols = [node.label for node in p.nodes() if node.label in '🍎 🐱 🚗 🌙 🎈 🐟 ⚽ 🌻 🎁'.split()]
    assert len(symbols) == 9, symbols
    p.tap('^Hide emoji$')

    def find(shift=0):
        wanted = p.see('^Find .* of 3$').label.split()[1]
        p.tap(f'^{(symbols.index(wanted) + shift) % 9 + 1}$')
    find(1)
    p.see('^Try again · Remember the positions$')
    p.tap('^Hide emoji$')
    for _ in range(3):
        find()
    p.see('^Challenge complete$')


def piano(p):
    p.practice('Piano')
    p.see('Repeat the melody', 25)
    keys = {node.label: node for node in p.nodes() if re.fullmatch('[A-G]', node.label)}
    assert len(keys) == 7, list(keys)
    known, resets = '', 0
    while not p.all('^Challenge complete$'):
        for key in 'CDEFGAB':
            p.press(keys[key], .5)
            label = p.see('Repeat the melody|^Challenge complete$').label
            if label == 'Challenge complete' or f'· {len(known) + 1} of' in label:
                known += key
                break
            # A wrong key starts the melody again.
            assert '· 0 of' in label or known == '', label
            resets += 1
            for right in known:
                p.press(keys[right], .5)
        else:
            raise AssertionError(f'no key follows {known}')
        assert len(known) < 9
    assert resets


def pairs(p):
    p.practice('Pairs')
    p.see('Find the pairs · 0 of 4')
    cells = {int(node.label): node for node in p.nodes() if re.fullmatch('[1-8]', node.label)}
    symbols = {}
    for number, other in zip(range(1, 9), [2, 3, 4, 5, 6, 7, 8, 1]):
        if p.all('^Challenge complete$'):
            return
        if len([node for node in p.nodes() if node.label == str(number)]) == 0:
            continue
        p.press(cells[number])
        symbols[number] = p.see('^[★☀♥♫]$').label if not symbols else next(
            node.label for node in p.nodes() if node.box == cells[number].box or
            abs(node.box[0] - cells[number].box[0]) < 30 and abs(node.box[1] - cells[number].box[1]) < 30)
        p.press(cells[other], 1.6)
    for symbol in '★☀♥♫':
        for number in [number for number, found in symbols.items() if found == symbol]:
            p.press(cells[number])
    p.see('^Challenge complete$')


def flags(p):
    p.practice('Flags')
    for number in range(3):
        node = p.see('stripes: ')
        way, colors = node.label.split(' stripes: ')
        names = STRIPES[colors]
        answer = names[0] if way == 'Vertical' or len(names) == 1 else names[1]
        choices = [n for n in p.nodes() if any(n.label in found for found in STRIPES.values())]
        assert len(choices) == 4 and answer in [n.label for n in choices], [n.label for n in choices]
        p.press(next(n for n in choices if n.label != answer))
        p.see('^Try again$')
        p.press(next(n for n in p.nodes() if n.label == answer))
    p.see('^Challenge complete$')


def sheep(p):
    p.practice('Sheep')
    p.tap('^Sleeping sheep$')
    p.press(p.all('^Awake sheep$')[0])
    p.see('Tap the sleeping sheep · 1 of 3')
    for number in '123':
        p.see(f'Tap the sleeping sheep · {number} of 3')
        p.tap('^Sleeping sheep$')
    p.see('^Challenge complete$')


def privacy_off(p):
    p.tab('Settings')
    for title in ['Daily backups', 'Health Connect', 'Automatic sleep detection', 'Automation']:
        p.reach(f'^{title}$')
    # A release build does not let the shell read its files.
    prefs = p.shell(f'run-as {p.package} sh -c "cat shared_prefs/*.xml" 2>/dev/null; true')
    assert '"since"' not in prefs, prefs


def alarm_request(p):
    p.open('-a', 'android.intent.action.SET_ALARM', '--ei', 'android.intent.extra.alarm.HOUR', '6',
           '--ei', 'android.intent.extra.alarm.MINUTES', '15', '--es', 'android.intent.extra.alarm.MESSAGE',
           'Flight', '--ez', 'android.intent.extra.alarm.SKIP_UI', 'true',
           '--eial', 'android.intent.extra.alarm.DAYS', '1,2,7')
    p.see('^Flight$')
    p.see('^06:15$|^6:15')
    p.see('Mon.*Sat.*Sun|Mon.*Sun')
    p.turn()
    p.see('^Flight$')
    p.tap('^Cancel$')
    p.tab('Alarms')
    p.see('^No alarms yet$')


def alarm_editor(p):
    p.editor()
    p.tap('^Monday$')
    p.switch('^Wake on movement$')
    p.see('^Movement window$')
    p.switch('^Halve each snooze$')
    p.reach('After the first snooze')
    p.press(p.reach('^15 min total$'))
    p.see('The last snooze shortens')
    p.turn()
    p.see('The last snooze shortens')
    p.reach('After the first snooze', up=True)
    field = p.reach('^Wake up$', up=True)
    p.press(field)
    p.shell('input', 'keyevent', '123', *['67'] * 8)
    p.type('Morning')
    p.hide_keyboard()
    p.turn()
    p.see('^Morning$')
    p.tap('^Save alarm$')
    p.see('^Morning')
    p.turn()
    p.tap('^Morning')
    p.see('^Mon$')
    p.reach('After the first snooze')
    p.reach('The last snooze shortens')
    p.press(p.reach('^Delete alarm$', below=1320))
    p.see('^No alarms yet$')


def tracking_and_diary(p):
    p.tap('Start sleep')
    p.animating = True
    p.see('Finish sleep')
    time.sleep(3)
    p.tap('Finish sleep')
    p.animating = False
    p.see('Start sleep')
    p.tab('Sleep log')
    p.tap('^30 days$')
    p.reach('^Phone movement')
    p.press(p.reach('^How did you sleep', below=1310))
    p.type('Quiet night')
    p.hide_keyboard()
    p.press(p.reach('^Save note$', below=1310), 2)
    p.turn()
    p.reach('^Quiet night$', below=1310)
    p.press(p.reach('^Delete night$', up=True))
    p.tap('^Delete$')
    p.see('^Log sleep manually$')
    p.tap('^Log sleep manually$')
    p.tap('^Save night$')
    p.see('8h 0?0m|^8h$|8 h')


def relaxation(p):
    p.tab('Relax')
    p.press(p.reach('^Play sounds$'))
    p.animating = True
    p.reach('^Stop ·', up=True)
    p.tap('^Stop ·')
    p.animating = False
    p.see('^Play sounds$')
    p.press(p.reach('^Start.*breathing', below=1310))
    p.animating = True
    p.press(p.reach('^End guide$', below=1310))
    p.animating = False
    p.reach('^Start.*breathing', below=1310)
    p.tab('Settings')
    p.see('^Bedtime reminder$')
    p.reach('^Restore$')


def lucid_cues(p):
    p.tab('Settings')
    p.tap('^Search settings$')
    p.type('lucid')
    p.hide_keyboard()
    p.tap('^Lucid dreaming cues$')
    p.see('^After 5 h: 3 cues, 20 s apart. Again every 60 min.$')
    p.press(p.reach('^Bell$'))
    p.press(p.reach('^Try cue$'))
    assert not p.all('could not play')
    p.press(p.reach('^4½ h$'))
    p.press(p.reach('^5$'))
    p.press(p.reach('^30 s$'))
    p.press(p.reach('^Once$'))
    p.reach('^After 4 h 30 min: 5 cues, 30 s apart. Once a night.$', up=True)
    p.turn()
    p.see('^After 4 h 30 min: 5 cues, 30 s apart. Once a night.$')
    p.shell('am', 'force-stop', p.package)
    p.open()
    p.tab('Settings')
    p.reach('^After 4 h 30 min: 5 cues, 30 s apart. Once a night.$')


def main():
    serial, package, *names = sys.argv[1:]
    if package in ORIGINAL:
        raise SystemExit(f'{package} may hold real sleep data; use a test installation')
    live = '--live' in names
    if live:
        names.remove('--live')
    phone = Phone(serial, package, live)
    cases = [backup_details, tabs_keep_place, back_closes_search, browse_and_search, odd_symbol, numbers,
             typed_math, emoji, piano, pairs, flags, sheep, privacy_off, alarm_request, alarm_editor,
             tracking_and_diary, relaxation, lucid_cues]
    passed = total = 0
    for case in cases:
        if names and case.__name__ not in names:
            continue
        total += 1
        phone.animating = False
        phone.shell('pm', 'clear', package)
        phone.shell('settings', 'put', 'system', 'user_rotation', '0')
        try:
            phone.open()
            case(phone)
            assert phone.shell('pidof', package).strip(), 'the app stopped'
        except (AssertionError, LookupError, StopIteration, ValueError, subprocess.SubprocessError) as error:
            print(f'FAIL {case.__name__}: {type(error).__name__} {str(error)[:900]}', flush=True)
            continue
        passed += 1
        print(f'PASS {case.__name__}', flush=True)
    print(f'{passed} of {total} Sleep screen tests passed on {package}')
    raise SystemExit(passed != total)


if __name__ == '__main__':
    main()
