# Covers: stdlib.ipaddress
from ipaddress import ip_address, IPv4Address, IPv6Address, v4_int_to_packed, v6_int_to_packed

for source in ['0.0.0.0', '192.0.2.128', '255.255.255.255', '::', '::1', '2001:DB8:0:0:1:0:0:1', '::ffff:c000:280', 'ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff']:
    a = ip_address(source)
    print(a, repr(a), type(a).__name__, a.version, a.max_prefixlen, int(a))
    print(a.compressed, a.exploded, a.reverse_pointer)
    pack = v4_int_to_packed if a.version == 4 else v6_int_to_packed
    print(list(a.packed), ip_address(a.packed) == a, pack(int(a)) == a.packed)
print(IPv4Address(1), IPv6Address(1), ip_address(2**32))
print(ip_address('192.0.2.1') + 2, IPv6Address('2001:db8:1::') - 1)
