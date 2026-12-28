# Covers: stdlib.logging
import io
import logging as log


out = io.StringIO()
child = log.getLogger('app.io.reader')
print(child.parent is log.root, child.getEffectiveLevel(), child.hasHandlers())
parent = log.getLogger('app')
print(child.parent is parent, len(parent.getChildren()))
branch = parent.getChild('io')
print(child is branch.getChild('reader'), child.parent is branch, parent.parent is log.root)
print({child} == branch.getChildren(), {branch} == parent.getChildren())
parent.setLevel('DEBUG')
handler = log.StreamHandler(out)
handler.setLevel('INFO')
handler.setFormatter(log.Formatter('%(levelname)s %(name)s %(tag)s %(message)s', defaults={'tag': 'base'}))
parent.addHandler(handler)
parent.addHandler(handler)
parent.addFilter(lambda record: False)
handler.addFilter(log.Filter('app.io'))
parent.warning('filtered')
log.getLogger('app.iot').error('wrong branch')
child.debug('below threshold')
child.info('first %s', 'message')
child.warning('%(count)d items', {'count': 3})
branch.setLevel(log.ERROR)
child.warning('too low')
child.setLevel(log.DEBUG)
context = log.LoggerAdapter(child, {'tag': 'outer'}, merge_extra=True)
context.error('extra', extra={'tag': 'inner'})
context.info('again')
log.disable(log.ERROR)
child.error('disabled')
log.disable(log.NOTSET)
log.addLevelName(25, 'NOTICE')
child.log(25, 'named')
print(log.getLevelName(25), log.getLevelName('NOTICE'), log.getLevelName(42))
print(child.hasHandlers(), repr(out.getvalue()))
branch.propagate = False
print(child.hasHandlers())
child.warning('unhandled')
branch.addHandler(log.NullHandler())
child.warning('discarded')
for level in ['wrong', None]:
    try:
        parent.setLevel(level)
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, str(exc))
try:
    child.error('bad', extra={'name': 3})
except KeyError as exc:
    print(str(exc))
