# Covers: stdlib.ntpath stdlib.ipaddress stdlib.configparser stdlib.tomllib
import ntpath
from ipaddress import ip_interface, ip_network
from configparser import ConfigParser
from tomllib import loads

service = loads('''[server]
host = "192.0.2.5/24"
root = 'C:\\demo'
logs = ["a.txt", "b.txt"]
''')['server']
options = ConfigParser()
options.read_dict({'DEFAULT': {'root': service['root']}, 'logs': {'path': '%(root)s/logs'}})
paths = [ntpath.normpath(ntpath.join(options['logs']['path'], f)) for f in service['logs']]
print(ntpath.commonpath(paths), paths)
host = ip_interface(service['host'])
print(host.ip in ip_network('192.0.2.0/24'), list(host.network.subnets(new_prefix=25)))
