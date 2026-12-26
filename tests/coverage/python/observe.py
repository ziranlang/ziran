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
    # Some public ttk constructors have the same class object. Preserve the
    # spelling only for a direct first argument, as in check(ttk.LabelFrame(root)).
    # Match both calls and the exact object passed into the check.
    constructors = {}
    consumers = {}
    for node in ast.walk(tree):
        if not isinstance(node, ast.Call) or not node.args or not isinstance(node.func, ast.Name):
            continue
        arg = node.args[0]
        if (isinstance(arg, ast.Call) and isinstance(arg.func, ast.Attribute)
                and isinstance(arg.func.value, ast.Name) and arg.func.value.id == 'ttk'):
            position = (arg.lineno, arg.end_lineno, arg.col_offset, arg.end_col_offset)
            constructors[position] = arg.func.attr
            consumers[node.lineno, node.end_lineno, node.col_offset, node.end_col_offset] = position
    program = compile(tree, filename, 'exec')
    tool = sys.monitoring
    slot = tool.COVERAGE_ID
    calls = {}
    observed = set()
    scope = {'__name__': '__main__', '__file__': filename}
    pending = {}
    aliases = {}

    def instrument(code):
        for item in code.co_consts:
            if isinstance(item, CodeType):
                instrument(item)
        for op in dis.get_instructions(code):
            if op.opname in ('CALL', 'CALL_KW'):
                calls[code, op.offset] = op.positions
        tool.set_local_events(slot, code, tool.events.CALL)

    def record(code, offset, function, first):
        position = calls.get((code, offset))
        if position in constructors:
            pending.pop((code, position), None)
            spelling = constructors[position]
            module = sys.modules.get('tkinter.ttk')
            namespace = sys._getframe(1).f_locals.get('ttk', scope.get('ttk'))
            if (module is not None and namespace is module and isinstance(function, type)
                    and getattr(module, spelling, None) is function and function.__name__ != spelling):
                pending[code, position] = (function, spelling)
        if position in consumers:
            constructor = pending.pop((code, consumers[position]), None)
            if constructor is not None and type(first) is constructor[0]:
                aliases[id(first)] = (first, constructor[1])
        name = methods.get(position)
        if name is None:
            return
        if isinstance(function, MethodType):
            first, function = function.__self__, function.__func__
        cls = type(first)
        if cls.__module__ not in ('tkinter', 'tkinter.ttk'):
            raise ValueError(f'Unexpected receiver for {name}: {cls}')
        if getattr(cls, name) is not function:
            raise ValueError(f'Unexpected dispatch for {cls}.{name}')
        # Keep the object alive so its identity cannot be reused by another widget.
        spelling = aliases[id(first)][1] if id(first) in aliases else cls.__name__
        observed.add(f'stdlib.{cls.__module__}.{spelling}.{name}')

    tool.use_tool_id(slot, 'Python coverage')
    try:
        tool.register_callback(slot, tool.events.CALL, record)
        instrument(program)
        exec(program, scope)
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
