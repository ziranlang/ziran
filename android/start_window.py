"""start_window.py MANIFEST OUTPUT RESOURCES: the window Android shows until an app draws.

Before Android 12 that window is the theme's background, and Android's own themes have
an empty one. An app that names one of those gets its icon there, on the background of
Material UI's pages. Games, which are full screen, always get the dark one. An app with a theme of
its own keeps it.
"""
from pathlib import Path
import sys
from xml.etree import ElementTree as ET

ANDROID = 'http://schemas.android.com/apk/res/android'
THEME, ICON = f'{{{ANDROID}}}theme', f'{{{ANDROID}}}icon'
# With the size of a launcher icon.
PICTURE = '''    <item android:drawable="@color/ziran_start" />
    <item android:drawable="%s" android:gravity="center"
        android:width="108dp" android:height="108dp" />
'''


def write(path, root, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('<?xml version="1.0" encoding="utf-8"?>\n'
                    f'<{root} xmlns:android="{ANDROID}">\n{content}</{root}>\n')


def style(parent, items):
    lines = ''.join(f'        <item name="android:{name}">{value}</item>\n'
                    for name, value in items.items())
    return f'    <style name="ZiranStart" parent="{parent}">\n{lines}    </style>\n'


def main(source, output, resources):
    ET.register_namespace('android', ANDROID)
    ET.register_namespace('tools', 'http://schemas.android.com/tools')
    manifest = ET.parse(source)
    application = manifest.getroot().find('application')
    theme = application.get(THEME, '') if application is not None else ''
    if not theme.startswith('@android:style/'):
        return False
    game = theme.endswith('.Fullscreen')
    for folder, color in (('values', '#fafafa'), ('values-night', '#121212')):
        write(resources / folder / 'ziran_start_color.xml', 'resources',
              f'    <color name="ziran_start">{"#121212" if game else color}</color>\n')
    plain, icon = {'windowBackground': '@color/ziran_start'}, application.get(ICON)
    name = 'ziran_start_theme.xml'
    write(resources / 'values' / name, 'resources', style(theme, plain))
    if icon:
        # Android 5 ignores the size of a layer and would stretch the icon.
        write(resources / 'drawable-v23/ziran_start.xml', 'layer-list', PICTURE % icon)
        write(resources / 'values-v23' / name, 'resources',
              style(theme, {'windowBackground': '@drawable/ziran_start'}))
    # Android 12 and later put the icon there themselves.
    write(resources / 'values-v31' / name, 'resources',
          style(theme, {**plain, 'windowSplashScreenBackground': '@color/ziran_start'}))
    application.set(THEME, '@style/ZiranStart')
    manifest.write(output, encoding='utf-8', xml_declaration=True)
    return True


if __name__ == '__main__':
    print('own' if main(sys.argv[1], sys.argv[2], Path(sys.argv[3])) else 'kept')
