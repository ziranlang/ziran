"""Scene2D identities across typed aliases, sibling objects and action pools."""
import action_cases


def identities():
    for name in action_cases.CLASSES:
        other = 'IntAction' if name == 'FloatAction' else 'FloatAction'
        yield (action_cases.PACKAGE + name, name, f'new {name}()', f'new {other}()',
               'var actor = new Actor(); actor.setX(seed); alias.setTarget(actor); var target = value.getTarget(); return target == null ? -999 : target.getX();')
    for name, factory in [('MoveToAction', 'moveTo(3,4)'), ('SequenceAction', 'sequence()'),
                          ('DelayAction', 'delay(2)'), ('VisibleAction', 'show()')]:
        yield (action_cases.PACKAGE + name, name, 'Actions.' + factory, 'new IntAction()',
               'var actor = new Actor(); actor.setY(seed); alias.setTarget(actor); var target = value.getTarget(); return target == null ? -999 : target.getY();')


def type_checks():
    for index, (owner, *_) in enumerate(identities()):
        for seed in (-3, 17):
            yield owner, '@type', f'sceneIdentity{index}({seed})'


def cases():
    yield from type_checks()


def helpers(language):
    for index, (_, name, ctor, foreign, operation) in enumerate(identities()):
        if language == 'java':
            yield (f'static Object sceneIdentity{index}(int seed) {{ var value = {ctor}; '
                   f'Object wide = value; Object other = {foreign}; '
                   f'if (!(wide instanceof {name}) || other instanceof {name}) return "wrong class"; '
                   f'{name} alias = ({name})wide; {operation} }}\n')
        else:
            yield (f'function sceneIdentity{index}(seed:number) {{ const value = {ctor}; '
                   f'const wide:unknown = value; if (!ClassReflection.isInstance({name},wide) || '
                   f'ClassReflection.isInstance({name},{foreign})) return "wrong class"; '
                   f'const alias = wide as {name}; {operation} }}\n')
