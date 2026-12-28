# Covers: stdlib.unittest stdlib.logging
import logging
import unittest
from io import StringIO


case = unittest.TestCase()
stream = StringIO()
handler = logging.StreamHandler(stream)
logger = logging.getLogger('service')
logger.addHandler(handler)
logger.setLevel(logging.WARNING)
child = logger.getChild('worker')
with case.assertLogs('service', level='INFO') as outer:
    logger.debug('filtered')
    child.info('item %d', 7)
    with case.assertLogs(logger, level=logging.ERROR) as inner:
        child.warning('below')
        logger.error('stop')
    child.warning('retry')
print(outer.output, inner.output, [(r.name, r.levelno, r.getMessage()) for r in outer.records])
with case.assertNoLogs(logger, 'WARNING') as empty:
    child.info('ignored')
print(empty)
for context, action in [(case.assertLogs(logger, 'ERROR'), child.warning),
                        (case.assertNoLogs('service'), child.info)]:
    try:
        with context:
            action('message')
    except AssertionError as exc:
        print(str(exc))
try:
    with case.assertLogs(logger):
        raise ValueError('propagates')
except ValueError as exc:
    print(str(exc))
print(logger.handlers == [handler], logger.propagate, logger.level)
child.warning('restored')
print(repr(stream.getvalue()))
