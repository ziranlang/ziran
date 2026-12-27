# Covers: stdlib.ipaddress.IPv4Network stdlib.ipaddress.IPv6Network stdlib.ipaddress.IPv4Interface stdlib.ipaddress.IPv6Interface
# Reads: stdlib.ipaddress.AddressValueError.args stdlib.ipaddress.IPv4Interface.hostmask stdlib.ipaddress.IPv4Network.broadcast_address stdlib.ipaddress.IPv4Network.hostmask stdlib.ipaddress.IPv6Interface.hostmask stdlib.ipaddress.IPv6Network.broadcast_address stdlib.ipaddress.IPv6Network.hostmask stdlib.ipaddress.NetmaskValueError.args
import ipaddress as ip

for net in (ip.IPv4Network('203.0.113.192/27'), ip.IPv6Network('2001:db8:33::/115')):
    print(net.hostmask, net.broadcast_address)
    print(int(net.broadcast_address) - int(net.network_address) == int(net.hostmask))
for iface in (ip.IPv4Interface('192.0.2.7/30'), ip.IPv6Interface('2001:db8::2/126')):
    print(iface.hostmask, iface.hostmask == iface.network.hostmask)
for ctor, invalid in ((ip.IPv4Address, '10.0.0.301'), (ip.IPv4Network, '10.0.0.0/33')):
    try:
        ctor(invalid)
    except (ip.AddressValueError, ip.NetmaskValueError) as error:
        print(type(error).__name__, error.args)
