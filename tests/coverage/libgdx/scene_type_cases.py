"""Scene2D identities across typed aliases, sibling objects and action pools."""
import action_cases


def identities():
    for name in action_cases.CLASSES:
        if name == 'CountdownEventAction':
            yield (action_cases.PACKAGE + name, name, 'new CountdownEventAction(Event.class,2)',
                   'new DelayAction()', 'alias.setActive(seed > 0); return value.isActive();')
            continue
        if name == 'LayoutAction':
            yield (action_cases.PACKAGE + name, name, 'new LayoutAction()', 'new VisibleAction()',
                   'alias.setLayoutEnabled(seed > 0); return value.isEnabled();')
            continue
        other = 'IntAction' if name == 'FloatAction' else 'FloatAction'
        yield (action_cases.PACKAGE + name, name, f'new {name}()', f'new {other}()',
               'var actor = new Actor(); actor.setX(seed); alias.setTarget(actor); var target = value.getTarget(); return target == null ? -999 : target.getX();')
    for name, factory in [('MoveToAction', 'moveTo(3,4)'), ('SequenceAction', 'sequence()'),
                          ('DelayAction', 'delay(2)'), ('VisibleAction', 'show()')]:
        yield (action_cases.PACKAGE + name, name, 'Actions.' + factory, 'new IntAction()',
               'var actor = new Actor(); actor.setY(seed); alias.setTarget(actor); var target = value.getTarget(); return target == null ? -999 : target.getY();')
    scene = action_cases.SCENE
    yield (scene + 'utils.FocusListener$FocusEvent', 'FocusEvent', 'new FocusEvent()', 'new InputEvent()',
           'alias.setFocused(seed > 0); return value.isFocused();')
    actors = {
        'Actor': '', 'Group': '', 'Widget': '', 'WidgetGroup': '', 'Stack': '',
        'HorizontalGroup': '', 'VerticalGroup': '', 'Container': '', 'Table': '', 'Button': '',
        'Touchpad': '0, new TouchpadStyle()',
        'Image': '', 'ScrollPane': 'new Actor()',
        'SplitPane': 'new Actor(), new Actor(), false, new SplitPaneStyle(new BaseDrawable())',
        'ProgressBar': '0, 10, 1, false, new ProgressBarStyle(new BaseDrawable(), new BaseDrawable())',
    }
    for name, args in actors.items():
        owner = scene + ('' if name in ('Actor', 'Group') else 'ui.') + name
        other = 'Event' if name == 'Actor' else 'Actor'
        yield (owner, name, f'new {name}({args})', f'new {other}()',
               'alias.setPosition(seed, 4); return value.getX();')
    for name in ('Event', 'InputEvent'):
        other = 'Actor' if name == 'Event' else 'Event'
        yield (scene + name, name, f'new {name}()', f'new {other}()',
               'alias.setBubbles(seed > 0); return value.getBubbles();')
    for name in ('ClickListener', 'DragListener'):
        yield (scene + 'utils.' + name, name, f'new {name}()', 'new InputListener()',
               'alias.setButton(seed); return value.getButton();')
    yield (scene + 'utils.DragAndDrop$Payload', 'Payload', 'new Payload()', 'new Actor()',
           'alias.setObject(seed); return value.getObject();')


def event_enums():
    yield action_cases.SCENE + 'InputEvent$Type', 'Type', 'FocusEvent.Type.keyboard'
    yield action_cases.SCENE + 'utils.FocusListener$FocusEvent$Type', 'FocusEvent.Type', 'Type.touchDown'


def type_checks():
    for i, (owner, _, _) in enumerate(event_enums()):
        yield owner, '@type', f'sceneEnumIdentity{i}()'
    for index, (owner, *_) in enumerate(identities()):
        for seed in (-3, 17):
            yield owner, '@type', f'sceneIdentity{index}({seed})'


def cases():
    yield from type_checks()


def helpers(language):
    for i, (_, name, foreign) in enumerate(event_enums()):
        if language == 'java':
            yield (f'static Object sceneEnumIdentity{i}() {{ var values = {name}.values(); '
                   f'Object item = values[0]; Object other = {foreign}; values[0] = values[1]; '
                   f'var original = {name}.values()[0]; return original == item && !original.equals(other) && {name}.valueOf(original.name()) == item; }}\n')
        else:
            yield (f'function sceneEnumIdentity{i}() {{ const values = {name}.values(); '
                   f'const item:unknown = values[0]; values[0] = values[1]; '
                   f'return ClassReflection.isInstance({name},item) && !ClassReflection.isInstance({name},{foreign}) '
                   f'&& {name}.values()[0] == item; }}\n')
    for index, (_, name, ctor, foreign, operation) in enumerate(identities()):
        if language == 'java':
            yield (f'static Object sceneIdentity{index}(int seed) {{ var value = {ctor}; '
                   f'Object wide = value; Object other = {foreign}; '
                   f'if (!(wide instanceof {name}) || other instanceof {name}) return "wrong class"; '
                   f'{name} alias = ({name})wide; {operation} }}\n')
        else:
            ctor = ctor.replace('.class', '')
            yield (f'function sceneIdentity{index}(seed:number) {{ const value = {ctor}; '
                   f'const wide:unknown = value; if (!ClassReflection.isInstance({name},wide) || '
                   f'ClassReflection.isInstance({name},{foreign})) return "wrong class"; '
                   f'const alias = wide as {name}; {operation} }}\n')
