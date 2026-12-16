# Covers: stdlib.ipaddress
from ipaddress import ip_address, ip_interface, get_mixed_type_key

for src in ['192.0.2.10', '::', '2001:db8::ff', '::ffff:10.2.3.4']:
    address = ip_address(src)
    for spec in ['s', '>20s', 'b', '#_n', '_x', '#X']:
        print(format(address, spec))
    print(get_mixed_type_key(address))

for src in ['fe80::1%eth0/64', '::1/0', '::ffff:192.0.2.1/120']:
    i = ip_interface(src)
    print(i, i.with_prefixlen, i.exploded, i.reverse_pointer, i.is_loopback)
    print(get_mixed_type_key(i.network), i.network.exploded)
