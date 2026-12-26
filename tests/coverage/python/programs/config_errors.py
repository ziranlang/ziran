# Covers: stdlib.configparser
# Calls: stdlib.configparser.ConfigParser.getboolean
import configparser as cp

for text in ['name=value\n', '[a]\nkey=1\nKEY=2\n', '[test]\n[test]\n', '[a]\ninvalid\nanother\n', '[a]\nnovalue\n  extra\n']:
    try:
        cp.ConfigParser(allow_no_value='novalue' in text).read_string(text, source='demo.ini')
    except cp.Error as e:
        print(type(e).__name__, repr(str(e)), e.args)
p = cp.ConfigParser()
p.read_string('[a]\nmissing=%(absent)s\nloop=%(loop)s\nbad=100%\nflag=maybe\n')
for call in [lambda: p.get('absent', 'x'), lambda: p.get('a', 'absent'), lambda: p.get('a', 'missing'),
             lambda: p.get('a', 'loop'), lambda: p.get('a', 'bad'), lambda: p.getboolean('a', 'flag'),
             lambda: p.add_section('a'), lambda: p.set('a', 'key', '5%'), lambda: p.set('a', 'key', 42)]:
    try:
        call()
    except (cp.Error, ValueError, TypeError) as e:
        print(type(e).__name__, str(e))
