#!/usr/bin/env python3
"""Rebuild the real QR input fixture with python-qrcode 8.2 (BSD license)."""
from pathlib import Path
import qrcode

code = qrcode.QRCode(version=3, error_correction=qrcode.constants.ERROR_CORRECT_M,
                     box_size=4, border=4)
code.add_data('ZX library examples: real QR image')
code.make(fit=False)
code.make_image(fill_color='black', back_color='white').save(Path(__file__).with_name('qr.png'))
