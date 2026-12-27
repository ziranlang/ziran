# Covers: stdlib.wsgiref.util.guess_scheme
from wsgiref.util import guess_scheme

print(guess_scheme({}))
for https in ('on', 'ON', '1', 'yes', 'true', 'off', '0', ''):
    print(repr(https), guess_scheme({'HTTPS': https, 'SERVER_PORT': '443'}))
