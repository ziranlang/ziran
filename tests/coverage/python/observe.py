"""Record direct method calls on a fixture's selected receiver under CPython 3.13.

The ordinary, uninstrumented program supplies the reference stdout. This second
run attributes calls to concrete receiver types, including inherited methods.
It does not count references, untaken branches or calls inside the library.
"""
import ast
import dis
import json
from pathlib import Path
import sys
from types import CodeType, MethodType


def observe(source, filename, receiver):
    tree = ast.parse(source, filename)
    # Keep the spelling at the call site. For example, pack and pack_configure
    # share a function, but calling one does not test the other name.
    methods = {
        (node.lineno, node.end_lineno, node.col_offset, node.end_col_offset): node.func.attr
        for node in ast.walk(tree)
        if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute)
        and isinstance(node.func.value, ast.Name) and node.func.value.id == receiver
    }
    program = compile(tree, filename, 'exec')
    tool = sys.monitoring
    slot = tool.COVERAGE_ID
    calls = {}
    observed = set()

    def instrument(code):
        for item in code.co_consts:
            if isinstance(item, CodeType):
                instrument(item)
        for op in dis.get_instructions(code):
            if op.opname in ('CALL', 'CALL_KW') and op.positions in methods:
                calls[code, op.offset] = methods[op.positions]
        tool.set_local_events(slot, code, tool.events.CALL)

    def record(code, offset, function, first):
        name = calls.get((code, offset))
        if name is None:
            return
        if isinstance(function, MethodType):
            first, function = function.__self__, function.__func__
        cls = type(first)
        if cls.__module__ not in ('tkinter', 'tkinter.ttk'):
            raise ValueError(f'Unexpected receiver for {name}: {cls}')
        if getattr(cls, name) is not function:
            raise ValueError(f'Unexpected dispatch for {cls}.{name}')
        observed.add(f'stdlib.{cls.__module__}.{cls.__name__}.{name}')

    tool.use_tool_id(slot, 'Python coverage')
    try:
        tool.register_callback(slot, tool.events.CALL, record)
        instrument(program)
        exec(program, {'__name__': '__main__', '__file__': filename})
    finally:
        tool.register_callback(slot, tool.events.CALL, None)
        tool.free_tool_id(slot)
    if not observed:
        raise ValueError(f'No calls observed on {receiver} in {filename}')
    return sorted(observed)


if __name__ == '__main__':
    _, filename, receiver, output = sys.argv
    sys.argv = [filename]
    targets = observe(Path(filename).read_text(encoding='utf8'), filename, receiver)
    Path(output).write_text(json.dumps(targets), encoding='utf8')
