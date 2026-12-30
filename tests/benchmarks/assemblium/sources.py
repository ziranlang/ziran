"""Read only verified files from the pinned Assemblium tree."""
import hashlib
from urllib.request import urlopen

PIN = '67c98aa08a0b9a313a447895b96bc55201c1e301'
SHA256 = {
    'src/render/ttf.asm': '0d80897ce8990a68b5e7be8557b94c03fb155a6c735a5db7cede53ff9a5755d4',
    'src/render/audio_dec.asm': '77391fa2ab7c2057c85ca095a1fa7adaaf1651f45dddef853d91f0b086b6debc',
    'src/net/vp8_enc.asm': '48b7b2ac0d54be877cf649cfba1cc359258c6207edae8e59cfa80063c596938c',
    'src/js/vm.asm': '0acecf9f0b59ccbe5e7006e2fb4af001333e462eec2eb1d6719bf37b461c382d',
    'src/render/h264.asm': '2329a7cdb811f5d2331d3e0f895b289f78666f6f5ef59d856844b7aea4023274',
    'src/render/vp8.asm': 'd3554568eac9ec4ad7697e43b47de68f2066ad727c4a95432c6136bc7b5d0dd0',
    'src/render/layout.asm': 'fc2cb032244e3cab673ff4eb47dd3b7aeddb139342688c06a0bb4118d478b25c',
    'src/js/regex.asm': '8c7dfa35a86f5f42861abf1b867db0935588beef777cee9b3af1a5190a2d71cc',
    'include/abi.inc': '89835dce43a975a38ee35e387a0a3912c3da59d1f4537b6195d2d4cc7efbefc7',
    'include/syscall.inc': 'bd083deac5ecf20e5ca1f97ad422a45747659d06a9eb9b21017f7b4a114d6aef',
    'src/sys.asm': 'ef2085d5df2eb4db5690c8a7dce39591e72c3efa86963494969cce7c9d2a9bab',
    'src/mem.asm': 'e3cbea2a50af9d17947fedca282f675a40037c4d5423a118ca0edbed08716766',
    'src/util.asm': 'cf9539e7332439b1ac2e4f7195ddfa46d4a3de6d1d4cd391c4e137eef4487c19',
    'src/net/inflate.asm': '16dbbad0375d1544cfc9f88676151503b205cf8422fa8ef24c993d28e432d4b1',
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
