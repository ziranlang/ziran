# Covers: stdlib.ipaddress.IPV4LENGTH stdlib.ipaddress.IPV6LENGTH stdlib.ipaddress.AddressValueError stdlib.ipaddress.NetmaskValueError
# Calls: stdlib.ipaddress.AddressValueError.add_note stdlib.ipaddress.AddressValueError.with_traceback stdlib.ipaddress.IPv4Interface stdlib.ipaddress.IPv4Network.overlaps stdlib.ipaddress.IPv4Network.subnet_of stdlib.ipaddress.IPv4Network.supernet stdlib.ipaddress.IPv6Network.overlaps stdlib.ipaddress.IPv6Network.subnet_of stdlib.ipaddress.IPv6Network.supernet stdlib.ipaddress.NetmaskValueError.add_note stdlib.ipaddress.NetmaskValueError.with_traceback
import ipaddress as ip

print(ip.IPV4LENGTH, ip.IPV6LENGTH)
for net, other in ((ip.IPv4Network('192.0.2.0/24'), ip.IPv4Network('198.51.100.0/24')),
                   (ip.IPv6Network('2001:db8::/64'), ip.IPv6Network('2001:db8:1::/64'))):
    parent = net.supernet()
    print(parent, net.overlaps(parent), net.overlaps(other), net.subnet_of(parent), net.subnet_of(other))
for address in ('192.0.2.999', '192.0.2.1/44'):
    try:
        ip.IPv4Interface(address)
    except (ip.AddressValueError, ip.NetmaskValueError) as error:
        error.add_note(address)
        print(error.with_traceback(None) is error, type(error).__name__, error.args, error.__notes__)
