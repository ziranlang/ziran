# Covers: stdlib.ipaddress
from ipaddress import ip_interface, ip_address, IPv4Address, IPv6Address

for text in ['10.0.1.9/255.255.0.0', '192.0.2.5', '2001:db8:3::1/48', '::1']:
    i = ip_interface(text)
    print(i, repr(i), i.ip, i.network, i.netmask, i.hostmask)
    print(i.with_prefixlen, i.with_netmask, i.with_hostmask, i.compressed, i.exploded)
    print(isinstance(i, (IPv4Address, IPv6Address)), i == i.ip, i.ip in i.network, i == ip_interface(str(i)))

for text in ['fe80::1%en0', '::ffff:192.0.2.128', '2002:c000:0201::', '2001:0:4136:e378:8000:63bf:3fff:fdd2']:
    a = IPv6Address(text)
    print(a, a.ipv4_mapped, a.scope_id, a.sixtofour, a.teredo)
print(IPv4Address('198.51.100.7').ipv6_mapped)
