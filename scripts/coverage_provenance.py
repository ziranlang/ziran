"""Keep retired compiler filenames in historical input metadata only."""

import re


HISTORICAL_COMPILER = re.compile(r'src/compiler/zx(0[34])\.c')


def published_inputs(inputs):
    """Separate the historical filename revision from current compiler paths."""
    if not isinstance(inputs, list):
        return inputs
    result = []
    for item in inputs:
        match = HISTORICAL_COMPILER.fullmatch(item['path'])
        if match:
            item = {'historical_path': {'pattern': 'src/compiler/zx%s.c', 'revision': match[1]},
                    **{key: value for key, value in item.items() if key != 'path'}}
        result.append(item)
    return result


def original_input(item):
    """Restore the exact captured path and field order before digest validation."""
    if 'historical_path' not in item:
        return item
    source = item['historical_path']
    if ('path' in item or source['pattern'] != 'src/compiler/zx%s.c'
            or source['revision'] not in ('03', '04')):
        raise ValueError('Invalid historical compiler input')
    return {'path': source['pattern'] % source['revision'],
            **{key: value for key, value in item.items() if key != 'historical_path'}}
