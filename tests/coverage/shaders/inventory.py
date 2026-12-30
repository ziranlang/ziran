"""Regenerate selected validation rules and built-in names from pinned specifications."""
from pathlib import Path
from hashlib import sha256
import json
import re
import subprocess

ROOT = Path(__file__).resolve().parent.parent
SOURCES = {
    'glsl': dict(name='The OpenGL Shading Language', version='4.60.8',
                 url='https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.4.60.pdf',
                 sha256='b22b0c0967a1254c8a3487394d8a3bf72cd8a35a872a43c8a01e03bab3eeb468',
                 license='Khronos Specification Copyright License'),
    'wgsl': dict(name='WebGPU Shading Language', version='CRD 2026-11-28',
                 url='https://www.w3.org/TR/2026/CRD-WGSL-20261128/',
                 sha256='a7b57bb37bf4912512211e1ee26b8c829a1a42f3c9f45b0970d61f5cf115f079',
                 license='W3C Document License'),
}
RULES = {
    'Stages': 'vertex fragment compute',
    'Types': 'scalar vector matrix array structure sampler atomic pointer',
    'Expressions': 'swizzle indexing conversion type-mismatch arithmetic assignment',
    'Declarations': 'scope duplicate undefined constant parameter return-type',
    'Statements': 'branch loop switch discard break',
    'Source': 'comment syntax literal',
}


def inventory(lang, source):
    url = source['url']
    data = subprocess.check_output(["curl", "-fsSL", "--max-time", "45", url])
    if sha256(data).hexdigest() != source['sha256']:
        raise ValueError(f'{lang} specification changed')
    rules = dict(RULES)
    if lang == 'glsl':
        rules['Types'] = rules['Types'].replace(' pointer', '')
        rules['Stages'] += ' geometry tessellation-control tessellation-evaluation'
        rules['Source'] += ' macro version conditional'
        text = subprocess.check_output(['pdftotext', '-layout', '-', '-'], input=data).decode()
        chapter = text.split('\n8.1. Angle and Trigonometry Functions\n')[1].split('Chapter 9.')[0]
        functions = {name: url for name in re.findall(
            r'^(?:gen\w+|[biudg]?vec[234]|mat\w+|g?float|double|bool|u?int|void|g?vec\w+)\s+(\w+)\(', chapter, re.M)}
    else:
        rules['Source'] += ' enable diagnostic requires'
        rules['Statements'] += ' continuing const-assert'
        functions = {name: url + '#' + anchor for anchor, name in re.findall(
            r'<h4 [^>]*data-level="17\.[^"]+" id="([^"]+)".*?<span class="content"><code>(\w+)</code>', data.decode())}
    if len(functions) < 80:
        raise ValueError('Built-in extraction incomplete')
    features = [dict(id=key, name=key.replace('-', ' ').capitalize(), category=category, url=url)
                for category, keys in rules.items() for key in keys.split()]
    features.extend(dict(id='builtin.' + name, name=name, category='Built-in functions', url=link)
                    for name, link in sorted(functions.items()))
    out = dict(suite=lang, sources=[source], features=features, excluded=[])
    (ROOT / lang / 'inventory.json').write_text(json.dumps(
        {'$schema': '../inventory.schema.json', **out}, indent=2) + '\n')


for language, spec in SOURCES.items():
    inventory(language, spec)
