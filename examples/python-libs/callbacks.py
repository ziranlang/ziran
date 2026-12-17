"""Render actual example callbacks in each frontend without a case dispatcher."""
import ast
import json


def collect(trees, prefix="_callback_"):
    local_names = {statement.targets[0].id for tree in trees for statement in tree.body if isinstance(statement, ast.Assign) and isinstance(statement.targets[0], ast.Name)}
    registry = {}
    for tree in trees:
        for node in ast.walk(tree):
            if isinstance(node, ast.Lambda) and ast.dump(node) not in registry:
                parameters = {argument.arg for argument in node.args.args}
                captures = sorted(({name.id for name in ast.walk(node.body) if isinstance(name, ast.Name)} & local_names) - parameters)
                registry[ast.dump(node)] = (prefix + str(len(registry)), captures, node)
    return registry


def expression(node, lang, registry, render):
    if isinstance(node, ast.Lambda):
        if node.args.vararg or node.args.kwarg or node.args.kwonlyargs or node.args.defaults:
            raise ValueError('Example callbacks require fixed named arguments')
        name, captures, _ = registry[ast.dump(node)]
        parameters = [argument.arg for argument in node.args.args]
        arguments = ', '.join(parameters)
        expression = render(node.body, lang)
        if lang == 'python':
            return '(lambda' + (' ' + arguments if arguments else '') + ': ' + expression + ')'
        if lang in ('ts', 'js'):
            typed = ', '.join(parameter + (': any' if lang == 'ts' else '') for parameter in parameters)
            return '((' + typed + ') => ' + expression + ')'
        if lang == 'lua':
            return '(function(' + arguments + ') return ' + expression + ' end)'
        if lang == 'java':
            return 'Values.get(' + name + ', "apply")'
        context = 'zx_props(' + ', '.join(part for capture in captures for part in (json.dumps(capture), capture)) + ')' if captures else 'zx_object()'
        return 'zxv_bind(' + name + ', ' + context + ')'
    return None


def c99(registry, render):
    output = ''
    for name, captures, node in registry.values():
        output += 'static Value ' + name + '(Value context, Value arguments) {\n(void)context;\n(void)arguments;\n'
        output += ''.join('Value ' + capture + ' = zx_get(context, ' + json.dumps(capture) + ');\n' for capture in captures)
        output += ''.join('Value ' + argument.arg + ' = zx_get(arguments, ' + str(index) + ');\n' for index, argument in enumerate(node.args.args))
        value = render(node.body, 'c99')
        if isinstance(node.body, ast.Constant) and type(node.body.value) in (str, int, float):
            value = 'zx(' + value + ')'
        output += 'return ' + value + ';\n}\n'
    return output


def java(code, registry, render):
    for name, captures, node in registry.values():
        parameters = ', '.join(argument.arg for argument in node.args.args)
        arity = len(node.args.args)
        declaration = ('ExampleCallback' + str(arity) + ' ' + name + ' = (' + parameters + ') -> { return ' + render(node.body, 'java') + '; };\n') if arity else ('ExampleCallback ' + name + ' = () -> { ' + render(node.body, 'java') + '; return null; };\n')
        lines = code.splitlines()
        index = next(index for index, line in enumerate(lines) if 'Values.get(' + name + ',' in line)
        lines.insert(index, declaration)
        code = '\n'.join(lines)
    interface = ''
    for arity in sorted({len(node.args.args) for _, _, node in registry.values()}):
        interface += 'interface ExampleCallback' + (str(arity) if arity else '') + ' { Object apply(' + ', '.join('Object arg' + str(index) for index in range(arity)) + '); }\n'
    return code, interface
