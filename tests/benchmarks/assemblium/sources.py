"""Read only verified files from the pinned Assemblium tree."""
import hashlib
from urllib.request import urlopen

PIN = '67c98aa08a0b9a313a447895b96bc55201c1e301'
SHA256 = {
    'src/dom/css.asm': '7266d1e8870f4bd6c5a5ae497ea41f2ee2d3c09f263c5f67117203ca865bfc05',
    'src/dom/html.asm': '217265c9990166c04e815c4a817a660fcaa362eae0cf86dd6eefba3a260a2c24',
    'src/render/fb.asm': '5fa40eec3074f97b86db35c372dd32b70b1cf959f11d84ad6961dfe4f0ae915a',
    'src/render/png.asm': '94f7cb401a1dca226b48bcfb9215ac53f8c659d1ec5d55856ecfd9419c758ea1',
}


def fetch(path, label=None):
    digest = hashlib.sha256()
    data = bytearray()
    url = f'https://raw.githubusercontent.com/abedelez/assemblium/{PIN}/{path}'
    with urlopen(url, timeout=30) as stream:
        capture = label is None
        for line in stream:
            digest.update(line)
            if label and line.strip() == label.encode() + b':':
                capture = True
            if label and not line.strip():
                capture = False
            if capture:
                data.extend(line)
    if digest.hexdigest() != SHA256[path] or not data:
        raise ValueError(f'Cannot verify {path} ({label})')
    return bytes(data)
