# Covers: stdlib.logging
import logging
import io


record = logging.LogRecord('app.io', 20, 'app/io.py', 7, '%s:%d', ('file', 42), None, 'open')
print(record, record.getMessage(), record.filename, record.module)
for style, pattern in [('%', '%(levelname)s %(name)s %(message)s'), ('{', '{name} {lineno:03d} {message}'),
                       ('$', '$name ${levelno}: $message')]:
    fmt = logging.Formatter(pattern, style=style)
    print(fmt.usesTime(), fmt.format(record))
print(logging.Formatter('%(tag)s %(message)s', defaults={'tag': '-'}).format(record))
other = logging.makeLogRecord({'msg': 'hello %(who)s', 'args': {'who': 'π'}})
print(other.getMessage())
try:
    logging.Formatter('%(missing)s').format(other)
except ValueError as exc:
    print(str(exc))
first = io.StringIO()
second = io.StringIO()
handler = logging.StreamHandler(first)
handler.addFilter(logging.Filter('app'))
handler.terminator = '|'
print(handler.handle(record) is record)
print(handler.setStream(second) is first, handler.setStream(second))
other.name = 'apple'
print(handler.handle(other))
handler.addFilter(lambda r: logging.makeLogRecord({'msg': r.getMessage().upper()}))
print(handler.handle(record).getMessage(), record.getMessage())
print(first.getvalue(), second.getvalue())
record.created = 1600000000
record.msecs = 9
print(logging.Formatter('%(asctime)s %(message)s', '%Y').format(record))
print(logging.Formatter().formatException((ValueError, ValueError('reason'), None)))
for style, fmt in [('%', '%(missing)'), ('{', '{{field}}'), ('{', '{value!q}'), ('{', '{x:!!!}'),
                   ('$', '$'), ('$', '$$'), ('?', 'plain')]:
    try:
        logging.Formatter(fmt, style=style)
    except ValueError as error:
        print(str(error))


class Errors(logging.StreamHandler):
    def handleError(self, entry):
        print('rejected', entry is record)


failed = Errors(second)
failed.setFormatter(logging.Formatter('%(missing)s'))
failed.handle(record)
