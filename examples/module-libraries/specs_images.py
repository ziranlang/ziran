"""Real AVIF resources, authenticated image bytes and isolated album browsing.

qr.avif is a lossless AVIF encoding of the existing 148x148 QR PNG, produced
with avifenc --lossless. No desktop, picker or personal album is accessed.
"""
import hashlib
import json
from pathlib import Path

PNG = (Path(__file__).parent / 'fixtures/qr.png').read_bytes()
HEX = json.dumps(PNG.hex())
HASH = json.dumps(hashlib.sha256(PNG).hexdigest())
SIZE = len(PNG)


def helper(name, *args):
    return 'fixture("image-inputs.ts", ' + json.dumps(name) + ''.join(', ' + arg for arg in args) + ')'


CASES = {
    'avif/avif': [
        ('resource = ' + helper('avifResource'), None),
        ('resource.mime', 'image/avif'),
        ('decoded = m.decode(resource)', None),
        ('decoded.width', 148),
        ('decoded.height', 148),
        ('decoded.image.mime', 'image/x-ziran-rgba'),
        ('is_undefined(decoded.image["__ziranResource"])', False),
    ],
    'graphics/image': [
        (f'image = m.beginImage("image/png", {SIZE}, {HASH}, "record", 0)', None),
        ('is_undefined(image)', False),
        ('image.mime', 'image/png'),
        ('m.pollImage(image)', 'pending'),
        (f'm.appendRecordImage(image, {HEX})', True),
        ('m.finishImage(image)', True),
        # Native decoding starts on presentation, so readiness is still pending.
        ('m.pollImage(image)', 'pending'),
        ('m.cancelImage(image)', None),
        ('m.pollImage(image)', 'failed'),
        (f'invalid = m.beginImage("image/png", {SIZE}, "' + '0' * 64 + '", "record", 0)', None),
        (f'm.appendRecordImage(invalid, {HEX})', True),
        ('m.finishImage(invalid)', False),
        ('m.pollImage(invalid)', 'failed'),
    ],
    'image-folders/image-folders': [
        ('location = ' + helper('folderLocation'), None),
        ('listing = ' + helper('parse', 'm.request(' + helper('stringify', '{"op": "restore", "location": location}') + ')'), None),
        ('listing.state', 'ready'),
        ('listing.depth', 0),
        ('listing.limited', False),
        ('length(listing.entries)', 2),
        ('listing.entries[0].name', 'Album'),
        ('listing.entries[0].folder', True),
        ('listing.entries[1].name', 'qr.png'),
        ('listing.entries[1].folder', False),
        ('started = ' + helper('parse', 'm.request(\'{"op":"image","index":1,"preview":false}\')'), None),
        ('started.state', 'pending'),
        ('photo = ' + helper('waitFolder', 'm.request', 'started.image'), None),
        ('photo.state', 'ready'),
        ('photo.mime', 'image/png'),
        ('photo.width', 148),
        ('photo.height', 148),
        (helper('parse', 'm.request(' + helper('stringify', '{"op":"release","image":started.image}') + ')') + '.state', 'empty'),
        ('nested = ' + helper('parse', 'm.request(\'{"op":"enter","index":0}\')'), None),
        ('nested.depth', 1),
        ('nested.entries[0].name', 'qr.png'),
        (helper('parse', 'm.request(\'{"op":"up"}\')') + '.depth', 0),
        (helper('parse', 'm.request(\'{"op":"close"}\')') + '.state', 'empty'),
    ],
    'qr/frame': [
        ('image = ' + helper('qrImage', HEX, str(SIZE), HASH), None),
        ('decoded = m.decodeImage(image)', None),
        ('decoded.ok', True),
        ('decoded.text', 'ZX library examples: real QR image'),
        ('m.decodeImage(image).text', 'ZX library examples: real QR image'),
        (helper('releaseImage', 'image'), None),
        ('m.decodeImage(image).ok', False),
        ('m.decodeImage({"__ziranImage": 0}).ok', False),
        ('m.decodeImage({"__ziranImage": 2147483647}).error', 'request'),
    ],
}

FIXTURES = {name: ['examples/module-libraries/fixtures/qr.png',
                   'examples/module-libraries/fixtures/qr.avif',
                   'examples/module-libraries/image-inputs.ts',
                   'examples/module-libraries/specs_images.py'] for name in CASES}
