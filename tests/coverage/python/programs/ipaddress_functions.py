# Covers: stdlib.ipaddress.functools
import functools
import ipaddress
from ipaddress import functools as tools

print(ipaddress.functools is tools is functools)
network = ipaddress.ip_network('192.0.2.0/29')
print(ipaddress.functools.reduce(lambda total, ip: total + int(ip), network.hosts(), 0))
parse = tools.lru_cache(maxsize=2)(ipaddress.ip_address)
values = [parse('192.0.2.1'), parse('192.0.2.3'), parse('192.0.2.1')]
print(values[0] is values[2], tuple(parse.cache_info()))
print(tools.partial(ipaddress.ip_network, strict=False)('192.0.2.7/29') == network)
