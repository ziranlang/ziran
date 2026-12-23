"""What comes later in a React Native view covers what comes before it.

Every component is positioned there, so an absolute sibling has no advantage: a picture,
a field and a text after it lie above it.
"""
import base64
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
import zlib

ROOT = Path(__file__).resolve().parents[2]


def png(rgb):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return 'data:image/png;base64,' + base64.b64encode(
        b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 1, 1, 8, 2, 0, 0, 0))
        + chunk(b'IDAT', zlib.compress(b'\0' + bytes(rgb))) + chunk(b'IEND', b'')).decode()


PAGE = '''
import { AppRegistry, Image, Text, TextInput, View } from "MODULE/native.c";
const under = { position: "absolute", width: 60, height: 60 } as const;
const over = { width: 60, height: 60, backgroundColor: "#0000ff" };
const red = <Image source={{ uri: "RED" }} style={under} />;
function App() {
  return (
    <View style={{ flexDirection: "row" }}>
      <View>{red}<Image source={{ uri: "BLUE" }} style={over} /></View>
      <View>{red}<TextInput style={over} /></View>
      <View>{red}<Text style={over} /></View>
      <View>{red}<View style={over} /></View>
    </View>
  );
}
AppRegistry.registerComponent("Order", () => App);
setTimeout(() => console.log("ready"), 700);
'''


def inside(folder):
    page = Path(folder) / 'order.tsx'
    page.write_text(PAGE.replace('MODULE', os.path.relpath(ROOT / 'modules/react', folder))
                    .replace('RED', png((255, 0, 0))).replace('BLUE', png((0, 0, 255))))
    app = subprocess.Popen(['timeout', '60', ROOT / 'build/ziran-compile', 'run', page],
                           cwd=ROOT, stdout=subprocess.PIPE, text=True)
    assert app.stdout.readline() == 'ready\n'
    time.sleep(0.3)
    raw = subprocess.run(['import', '-window', 'root', '-crop', '240x60+0+0', '-depth', '8', 'rgb:-'],
                         check=True, stdout=subprocess.PIPE).stdout
    app.terminate()
    app.wait(20)
    found = [tuple(raw[(45 * 240 + column * 60 + 45) * 3:][:3]) for column in range(4)]
    assert found == [(0, 0, 255)] * 4, dict(zip(('Image', 'TextInput', 'Text', 'View'), found))
    print('PASS later components cover absolute ones')


if __name__ == '__main__':
    if '--inside' in sys.argv:
        with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
            inside(folder)
    else:
        env = {key: value for key, value in os.environ.items() if key not in (
            'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True)
