# Covers: stdlib.wsgiref
# Calls: stdlib.wsgiref.util.application_uri stdlib.wsgiref.util.is_hop_by_hop stdlib.wsgiref.util.request_uri stdlib.wsgiref.util.setup_testing_defaults stdlib.wsgiref.util.shift_path_info
import wsgiref.util as util
from wsgiref.util import application_uri, request_uri, shift_path_info

env = {'HTTPS': 'on', 'PATH_INFO': '/a b///./é;=,/../end/', 'QUERY_STRING': 'v=%2F'}
util.setup_testing_defaults(env)
print(env['SERVER_PORT'], env['wsgi.version'], env['wsgi.input'].read())
print(application_uri(env), request_uri(env), request_uri(env, include_query=False))
while env['PATH_INFO']:
    print(repr(shift_path_info(env)), repr(env['SCRIPT_NAME']), repr(env['PATH_INFO']))
print(shift_path_info(env))
del env['HTTP_HOST']
env['SERVER_PORT'] = '8443'
env['SCRIPT_NAME'] = '/a=b/'
print(application_uri(env), request_uri(env))
for name in ['cOnNeCtIoN', 'Connection-X', 'TE', 'Trailers', 'Upgrade']:
    print(name, util.is_hop_by_hop(name))
