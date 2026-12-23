"""check_activity.py SOURCE.c: the methods a game calls exist in LoveActivity.java.

The module ziran/love looks them up by name and types when the game starts. A module and
an SDK of different ages would build an app that ends there, so the build ends instead.
"""
from pathlib import Path
import re
import sys

ACTIVITY = Path(__file__).parent / 'java/com/ziran/app/LoveActivity.java'
CALL = re.compile(r'GetMethodID\(\s*env,\s*activity_class,\s*"(\w+)",\s*"([^"]+)"\s*\)')
METHOD = re.compile(r'public\s+([\w.]+(?:\[\])*)\s+(\w+)\(([^)]*)\)\s*\{')
SHORT = dict(void='V', boolean='Z', byte='B', char='C', short='S', int='I', long='J',
             float='F', double='D')
# Android's own.
INHERITED = {('startActivity', '(Landroid/content/Intent;)V')}


def descriptor(name, imports):
    plain = name.rstrip('[]')
    kind = SHORT.get(plain)
    if kind is None:
        kind = 'L' + imports.get(plain, 'java/lang/' + plain) + ';'
    return '[' * name.count('[]') + kind


def declared(text):
    imports = {name.rsplit('.', 1)[-1]: name.replace('.', '/')
               for name in re.findall(r'^import ([\w.]+);', text, re.M)}
    for result, name, parameters in METHOD.findall(text):
        kinds = [part.replace('final ', '').split()[0] for part in parameters.split(',') if part.strip()]
        yield name, '(%s)%s' % (''.join(descriptor(kind, imports) for kind in kinds),
                                descriptor(result, imports))


def main(source):
    known = INHERITED | set(declared(ACTIVITY.read_text()))
    wanted = set(CALL.findall(Path(source).read_text()))
    if not wanted:
        sys.exit(f'{source}: found no calls of the activity to check')
    missing = sorted(wanted - known)
    if missing:
        names = ', '.join(name + types for name, types in missing)
        sys.exit(f'The module ziran/love and this Ziran do not fit together: LoveActivity.java '
                 f'has no {names}. Pin both from the same Ziran.')


if __name__ == '__main__':
    main(sys.argv[1])
