"""Check that buttons and links draw their label with text-transform and one space between words.

Run: python3 tests/ui/button_labels.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
from halves import compare


def check(state):
    assert state['styled-narrow'].split(',')[3] > state['styled-lower'].split(',')[3], state


if __name__ == '__main__':
    compare('button_labels', 'Button labels', (480, 490), __doc__, check)
