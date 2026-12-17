"""Actual provider validation and lifetime without opening a camera."""
CASES = {
    'ocr/ocr': [
        ('bad = m.recognize(-1, 0)', None),
        ('bad.state', 'error'),
        ('bad.reason', 'image'),
        ('stopped = m.cancel()', None),
        ('stopped.state', 'idle'),
        ('m.poll().state', 'idle'),
        ('m.extract(-1, [], 0).reason', 'request'),
    ],
}
UNEXERCISED = {
    'ocr/ocr': 'Six-frontends exercise real provider validation/cancel/poll and invalid geometry requests only. Native modules/ocr/test-native.py separately verifies actual Tesseract text, date bounds and original geometry at 0/90/270 degrees. Physical camera acquisition, arbitrary printed task text removal and perspective correction are unexercised here.',
}
