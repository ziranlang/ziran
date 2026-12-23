#!/usr/bin/env python3
"""What the JavaScript library prints, encodes and refuses, against Node's own output."""
import js_functions

NAMES = ('capture_stack', 'console_functions', 'console_shapes', 'console_values',
         'date_locales', 'encoding', 'json_errors', 'old_names')


def main():
    js_functions.check([f'js_library/{name}.mjs' for name in NAMES])
    # A native program has no global object.
    js_functions.check(['js_library/global_this.mjs'], native=False)
    print('JavaScript library PASS')


if __name__ == '__main__':
    main()
