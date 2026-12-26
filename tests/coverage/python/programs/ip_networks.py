# Covers: stdlib.ipaddress
# Calls: stdlib.ipaddress.IPv4Network.hosts stdlib.ipaddress.IPv6Network stdlib.ipaddress.IPv6Network.hosts
from ipaddress import ip_network, ip_address, IPv4Network, IPv6Network

for text in ['192.0.2.7/24', '172.16.2.3/255.255.255.0', '198.51.100.113/0.0.0.15', '2001:db8::ff/63', '::/0']:
    n = ip_network(text, strict=False)
    print(repr(n), n.version, n.prefixlen, n.num_addresses, n.compressed, n.exploded)
    print(n.network_address, n.broadcast_address, n.netmask, n.hostmask)
    print(n.with_prefixlen, n.with_netmask, n.with_hostmask)
    print(n[1], n[-2], n[0] in n, n[-1] in n, n in n)
print(IPv4Network(('10.0.0.0', 8)), IPv6Network((0, 64)))
for text in ['192.0.2.0/30', '192.0.2.0/31', '192.0.2.1', '2001:db8::/126', '::/127', '::1']:
    n = ip_network(text)
    print(list(n), list(n.hosts()))
