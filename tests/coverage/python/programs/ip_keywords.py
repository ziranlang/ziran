# Covers: stdlib.ipaddress
# Calls: stdlib.ipaddress.IPv4Address stdlib.ipaddress.IPv4Network stdlib.ipaddress.IPv6Address stdlib.ipaddress.IPv6Interface stdlib.ipaddress.get_mixed_type_key stdlib.ipaddress.ip_interface stdlib.ipaddress.v4_int_to_packed
import ipaddress as ip

print(ip.__name__, ip.__version__, ip.IPV4LENGTH, ip.IPV6LENGTH)
a = ip.ip_address(address='192.0.2.4')
b = ip.IPv4Address(address='192.0.2.7')
print(list(ip.summarize_address_range(first=a, last=b)))
print(ip.ip_interface(address=(a, 24)), ip.IPv4Network(address=(b, 29), strict=False))
print(list(ip.collapse_addresses(addresses=[b, a, b, a + 1])))
print(list(ip.v4_int_to_packed(address=int(b))))
print(ip.get_mixed_type_key(obj=a), ip.get_mixed_type_key(obj=None) is NotImplemented)
print(ip.IPv6Interface(address='::1'), ip.IPv6Address(address=b'\0' * 16))
print(issubclass(ip.AddressValueError, ValueError), issubclass(ip.NetmaskValueError, ValueError))
for call in [lambda: ip.ip_address(1, address=2), lambda: ip.ip_interface('::1', strict=True),
             lambda: ip.IPv4Network('10.0.0.0/33'), lambda: ip.IPv6Address('1:::2'),
             lambda: ip.collapse_addresses([a, ip.ip_address('::')])]:
    try:
        call()
    except (TypeError, ValueError) as error:
        print(type(error).__name__)
items = [ip.ip_address('::1'), ip.ip_network('10.0.0.0/8'), ip.ip_address('10.0.0.1'),
         ip.ip_address('10.0.0.0'), ip.ip_network('10.0.0.0/16')]
print(sorted(items, key=ip.get_mixed_type_key))
