# Covers: stdlib.os.sysconf
import os
import posix

# These queries depend on the running kernel, machine or process. Compare
# fixed ABI limits here so the output is also meaningful inside a browser.
live = ('SC_ARG_MAX', 'SC_AVPHYS_PAGES', 'SC_CHILD_MAX', 'SC_CLK_TCK',
        'SC_MINSIGSTKSZ', 'SC_NPROCESSORS_CONF', 'SC_NPROCESSORS_ONLN',
        'SC_OPEN_MAX', 'SC_PAGE_SIZE', 'SC_PAGESIZE', 'SC_PHYS_PAGES',
        'SC_SIGQUEUE_MAX')
for name, key in sorted(os.sysconf_names.items()):
    if name in live:
        continue
    try:
        print(name, key, os.sysconf(name), posix.sysconf(key))
    except OSError as error:
        print(name, key, error.errno)

os.sysconf_names['SC_BC_STRING_MAX'] = os.sysconf_names['SC_CHAR_BIT']
print(os.sysconf('SC_BC_STRING_MAX'))
os.sysconf_names['custom'] = 555
for name in ('custom', 'missing', 'SC_CHAR_BIT\x00more', -1, 99999, None, 1.25, b'SC_CHAR_BIT', 2**40):
    try:
        print(os.sysconf(name))
    except (OSError, TypeError, ValueError, OverflowError) as error:
        print(type(error).__name__, str(error))
