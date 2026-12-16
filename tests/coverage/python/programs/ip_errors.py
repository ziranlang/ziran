# Covers: stdlib.ipaddress
import ipaddress as ip

for fn, value in [(ip.ip_address, '1.2.3'), (ip.ip_network, '10.0.0.2/24'), (ip.ip_interface, '1.2.3.4/33'),
                  (ip.IPv4Address, '127.0.00.1'), (ip.IPv4Address, '0.0.0.256'), (ip.IPv4Address, '1.x.3.4'),
                  (ip.IPv6Address, '1::2::3'), (ip.IPv6Address, 'zz::'), (ip.IPv6Address, '::1%'), (ip.IPv6Address, b'abc'), (ip.IPv6Address, '::1/128'),
                  (ip.IPv4Network, '10.0.0.0/255.0.255.0'), (ip.IPv6Network, '::/200')]:
    try:
        fn(value)
    except ValueError as error:
        print(type(error).__name__, str(error))

try:
    ip.ip_network('10.0.0.0/30')[4]
except IndexError as error:
    print(str(error))
