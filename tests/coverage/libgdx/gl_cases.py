"""Numeric token values compared to the independent pinned libGDX JAR.

This checks the value contract, including signed tokens and extension values.
It makes no claim about OpenGL entry points or renderer capability.
"""
import json
from pathlib import Path


def cases():
    fields = json.loads(Path(__file__).with_name('gl_fields.json').read_text())
    for owner, field in fields:
        yield owner, field, owner.rsplit('.', 1)[1] + '.' + field
