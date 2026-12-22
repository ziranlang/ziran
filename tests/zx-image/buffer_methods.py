#!/usr/bin/env python3
"""Check ziran/bytes/buffer against the output of Node's Buffer, natively and on the web."""
from number_methods import compare

if __name__ == '__main__':
    compare('buffer')
