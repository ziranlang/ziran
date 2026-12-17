# Covers: stdlib._opcode_metadata
import _opcode_metadata as metadata
from _opcode_metadata import opmap, _specializations, HAVE_ARGUMENT
print('named-imports', opmap is metadata.opmap,
      _specializations is metadata._specializations,
      HAVE_ARGUMENT == metadata.HAVE_ARGUMENT)

# Enumerate every export and table item, preserving release-specific order.
print(metadata.HAVE_ARGUMENT, metadata.MIN_INSTRUMENTED_OPCODE)
for name in ['_specializations', '_specialized_opmap', 'opmap']:
    table = getattr(metadata, name)
    print(name, type(table).__name__, len(table))
    for key, value in table.items():
        print(key, value, table[key] == value, key in table)
    print('absent', table.get('NOT_AN_OPCODE'), table.get('NOT_AN_OPCODE', -7))
    try:
        table['NOT_AN_OPCODE']
    except KeyError as error:
        print(type(error).__name__)

# Relate specialization families to both opcode maps and classify all values.
for base, family in metadata._specializations.items():
    print('family', base, metadata.opmap[base], len(family))
    for specialized in family:
        print(specialized, metadata._specialized_opmap[specialized])
print('argument', sum(value >= metadata.HAVE_ARGUMENT for value in metadata.opmap.values()))
print('instrumented', sum(value >= metadata.MIN_INSTRUMENTED_OPCODE for value in metadata.opmap.values()))

# Ordinary mutable dictionaries/lists, replacement, removal and reinsertion.
original = metadata.opmap['RESUME']
metadata.opmap['RESUME'] = -1
print('replace', metadata.opmap['RESUME'], len(metadata.opmap))
metadata.opmap['PROBE'] = 900
print('insert', list(metadata.opmap)[-1], metadata.opmap.pop('PROBE'))
metadata.opmap['RESUME'] = original
family = metadata._specializations['RESUME']
family.append('PROBE')
print('list-alias', metadata._specializations['RESUME'][-1], family.pop())
print('pop-missing', metadata.opmap.pop('PROBE', None))
try:
    metadata.opmap.pop('PROBE')
except KeyError as error:
    print(type(error).__name__)
old_size = len(metadata._specialized_opmap)
first = list(metadata._specialized_opmap)[0]
saved = metadata._specialized_opmap[first]
del metadata._specialized_opmap[first]
print('delete', first not in metadata._specialized_opmap, len(metadata._specialized_opmap) == old_size - 1)
metadata._specialized_opmap[first] = saved
print('reinsert', list(metadata._specialized_opmap)[-1] == first, len(metadata._specialized_opmap) == old_size)
