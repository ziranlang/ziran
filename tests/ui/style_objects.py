"""Check that a style object draws the same as the same styles written as CSS text.

Run: python3 tests/ui/style_objects.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
from halves import compare


def check(state):
    assert state['object-live'].split(',')[2] == '90', state


if __name__ == '__main__':
    compare('style_objects', 'Style objects', (400, 260), __doc__, check)
