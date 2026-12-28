# Covers: stdlib._colorize
from io import StringIO
import _colorize

for stream in (StringIO(), object()):
    print(_colorize.can_colorize(file=stream))
    for enabled in (True, False):
        colors = _colorize.get_colors(enabled, file=stream)
        print(repr(colors.RED + 'error' + colors.RESET), repr(colors.BOLD_GREEN),
              repr(colors.BACKGROUND_BLUE), repr(colors.INTENSE_BACKGROUND_MAGENTA))
with open('output.txt', 'w') as stream:
    print(_colorize.can_colorize(file=stream))
    print(_colorize.get_colors(file=stream) is _colorize.NoColors)
