# Covers: stdlib.configparser
from configparser import ConfigParser, DEFAULTSECT, MAX_INTERPOLATION_DEPTH

cfg = ConfigParser(defaults={'root': '/opt', 'port': '80'})
print(DEFAULTSECT, MAX_INTERPOLATION_DEPTH, cfg.sections(), list(cfg))
cfg.read_string('''[DEFAULT]
log = %(root)s/log
[server]
Host: localhost
PORT = 8080
path = %(log)s/%(host)s
flag = YES
ratio = 0.25
[client]
name = 50%% off
''')
print(cfg.sections(), list(cfg), len(cfg), cfg.defaults())
print(cfg.options('server'), list(cfg['server']), cfg.items('server'))
print(cfg['server']['PATH'], cfg.get('server', 'path', raw=True))
print(cfg.get('server', 'path', vars={'Root': '/tmp', 'host': 'test'}))
print(cfg.getint('server', 'PORT'), cfg.getfloat('server', 'ratio'), cfg['server'].getboolean('flag'))
print(cfg['client']['name'], cfg.has_section('DEFAULT'), cfg.has_option('client', 'log'))
print(cfg.get('absent', 'x', fallback='?'), cfg['server'].get('missing'), cfg['server'].getint('other', 42))
