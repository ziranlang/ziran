#!/usr/bin/env python3
"""A field in a game's view gets the phone keyboard it asks for.

    game-keyboard.py build APK ABI      # builds the game, without a device
    game-keyboard.py SERIAL APK         # installs it, tests it and removes it again

The device must be awake and unlocked. The PIN field also confirms its form with Enter.
"""
from pathlib import Path
import os
import re
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = 'org.ziranlang.test.gamekeyboard'
GAME = '''local ui = require("ziran/love/ui")
local page = require("./view")
function love.load() ui.open(page.view()) end
function love.draw()
  love.graphics.clear(0, 0, 0)
  ui.draw(0, 0, 320, 400)
end
function love.mousepressed(x, y, button, touch) ui.mousepressed(x, y, button, touch) end
function love.mousereleased(x, y, button, touch) ui.mousereleased(x, y, button, touch) end
function love.keypressed(key) ui.keypressed(key) end
function love.textinput(text) ui.textinput(text) end
'''
VIEW = '''import { signal } from "ziran";
const pin = signal("");
const confirmed = signal("");
export function view() {
  return () => (
    <main style={"width:100%;height:100%;background:" +
      (confirmed.value === "2468" ? "#00a040" : "#ffffff")}>
      <input id="text" style="position:absolute;top:0;left:0;width:300px;height:40px;" />
      <form onSubmit={() => { confirmed.value = pin.value; }}>
        <input id="pin" type="password" inputmode="numeric" value={pin.value}
          onInput={(value) => { pin.value = value; }}
          style="position:absolute;top:50px;left:0;width:300px;height:40px;" />
      </form>
      <input id="amount" inputmode="decimal"
        style="position:absolute;top:100px;left:0;width:300px;height:40px;" />
      <input id="mail" type="email"
        style="position:absolute;top:150px;left:0;width:300px;height:40px;" />
    </main>
  );
}
'''
# Android's numbers: text without suggestions, a PIN, a signed decimal, an address.
FIELDS = [('text', 0x91), ('pin', 0x12), ('amount', 0x3002), ('mail', 0x80021)]


def adb(*words):
    return subprocess.run(['adb', '-s', sys.argv[1], *words], timeout=90, text=True,
                          errors='replace', stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT).stdout


def color(x, y):
    data = subprocess.run(['adb', '-s', sys.argv[1], 'exec-out', 'screencap'], timeout=90,
                          stdout=subprocess.PIPE).stdout
    width, height = struct.unpack('<2I', data[:8])
    at = len(data) - (width * height - y * width - x) * 4
    return data[at:at + 3]


def build(apk, abi):
    with tempfile.TemporaryDirectory(prefix='ziran-game-keyboard-') as temporary:
        folder = Path(temporary)
        (folder / 'ziran.toml').touch()
        (folder / 'main.lua').write_text(GAME)
        (folder / 'view.tsx').write_text(VIEW)
        built = subprocess.run(
            ['sh', 'android/build.sh', 'build', folder / 'main.lua'], cwd=ROOT, text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            env={**os.environ, 'ZIRAN_ANDROID_ABIS': abi, 'ZIRAN_ANDROID_PACKAGE': PACKAGE,
                 'ZIRAN_ANDROID_APK': str(Path(apk).resolve())})
        assert not built.returncode, built.stdout[-2000:]


def main(apk):
    installed = adb('install', '-r', apk)
    assert 'Success' in installed, installed
    try:
        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-W', '-n', PACKAGE + '/com.ziran.app.LoveActivity')
        time.sleep(4)
        density = int(adb('shell', 'wm', 'density').split()[-1]) / 160
        bars = re.search(r'statusBars.*?frame=\[\d+,\d+\]\[\d+,(\d+)\]',
                         adb('shell', 'dumpsys', 'window'))
        top = int(bars[1]) if bars else round(30 * density)
        for at, (name, kind) in enumerate(FIELDS):
            y = top + round((50 * at + 20) * density)
            adb('shell', 'input', 'tap', str(round(60 * density)), str(y))
            time.sleep(2)
            state = adb('shell', 'dumpsys', 'input_method')
            found = re.findall(r'inputType=0x([0-9a-f]+)', state)
            assert found and int(found[-1], 16) == kind, (name, hex(kind), found[-3:])
            assert 'mInputShown=true' in state, name
            if name == 'pin':
                adb('shell', 'input', 'text', '2468')
                adb('shell', 'input', 'keyevent', 'KEYCODE_ENTER')
                time.sleep(1)
                assert color(10, top + round(300 * density)) == b'\0\xa0\x40', (
                    'Enter did not confirm')
    finally:
        adb('uninstall', PACKAGE)
    print('PASS game keyboard: text, PIN with Enter, amount and address')


if __name__ == '__main__':
    if sys.argv[1] == 'build':
        build(*sys.argv[2:])
    else:
        main(sys.argv[2])
