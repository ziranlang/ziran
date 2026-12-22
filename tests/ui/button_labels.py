"""Check that buttons draw their label with text-transform and collapsed spaces, as browsers do.

Run: python3 tests/ui/button_labels.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
from halves import compare


def check(state):
    assert state['styled-narrow'].split(',')[3] > state['styled-lower'].split(',')[3], state


if __name__ == '__main__':
    compare('button_labels', 'Button labels', (480, 460), __doc__, check)
