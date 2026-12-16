# Covers: stdlib.ipaddress
from ipaddress import ip_address

for text in ['0.0.0.0', '10.1.2.3', '100.64.1.1', '127.0.0.1', '169.254.0.1', '192.0.0.9', '192.0.2.1', '224.1.2.3', '255.255.255.255',
             '::', '::1', '::ffff:127.0.0.1', '64:ff9b:1::7', '2001:3::', '2001:db8::1', 'fc00::1', 'fe80::3', 'ff00::1']:
    a = ip_address(text)
    print(a, a.is_global, a.is_private, a.is_multicast, a.is_link_local, a.is_reserved, a.is_loopback, a.is_unspecified)
