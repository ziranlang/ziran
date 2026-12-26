# Covers: stdlib.ipaddress.IPv4Interface stdlib.ipaddress.v6_int_to_packed
# Reads: stdlib.ipaddress.IPv4Address.compressed stdlib.ipaddress.IPv4Address.exploded stdlib.ipaddress.IPv4Address.ipv6_mapped stdlib.ipaddress.IPv4Address.is_global stdlib.ipaddress.IPv4Address.is_link_local stdlib.ipaddress.IPv4Address.is_loopback stdlib.ipaddress.IPv4Address.is_multicast stdlib.ipaddress.IPv4Address.is_private stdlib.ipaddress.IPv4Address.is_reserved stdlib.ipaddress.IPv4Address.is_unspecified stdlib.ipaddress.IPv4Address.max_prefixlen stdlib.ipaddress.IPv4Address.packed stdlib.ipaddress.IPv4Address.reverse_pointer stdlib.ipaddress.IPv4Address.version stdlib.ipaddress.IPv4Interface.compressed stdlib.ipaddress.IPv4Interface.exploded stdlib.ipaddress.IPv4Interface.ip stdlib.ipaddress.IPv4Interface.is_global stdlib.ipaddress.IPv4Interface.is_link_local stdlib.ipaddress.IPv4Interface.is_loopback stdlib.ipaddress.IPv4Interface.is_multicast stdlib.ipaddress.IPv4Interface.is_private stdlib.ipaddress.IPv4Interface.is_reserved stdlib.ipaddress.IPv4Interface.is_unspecified stdlib.ipaddress.IPv4Interface.max_prefixlen stdlib.ipaddress.IPv4Interface.packed stdlib.ipaddress.IPv4Interface.reverse_pointer stdlib.ipaddress.IPv4Interface.version stdlib.ipaddress.IPv4Interface.with_hostmask stdlib.ipaddress.IPv4Interface.with_netmask stdlib.ipaddress.IPv4Interface.with_prefixlen stdlib.ipaddress.IPv4Network.compressed stdlib.ipaddress.IPv4Network.exploded stdlib.ipaddress.IPv4Network.is_global stdlib.ipaddress.IPv4Network.is_link_local stdlib.ipaddress.IPv4Network.is_loopback stdlib.ipaddress.IPv4Network.is_multicast stdlib.ipaddress.IPv4Network.is_private stdlib.ipaddress.IPv4Network.is_reserved stdlib.ipaddress.IPv4Network.is_unspecified stdlib.ipaddress.IPv4Network.max_prefixlen stdlib.ipaddress.IPv4Network.num_addresses stdlib.ipaddress.IPv4Network.prefixlen stdlib.ipaddress.IPv4Network.reverse_pointer stdlib.ipaddress.IPv4Network.version stdlib.ipaddress.IPv4Network.with_hostmask stdlib.ipaddress.IPv4Network.with_netmask stdlib.ipaddress.IPv4Network.with_prefixlen stdlib.ipaddress.IPv6Address.compressed stdlib.ipaddress.IPv6Address.exploded stdlib.ipaddress.IPv6Address.ipv4_mapped stdlib.ipaddress.IPv6Address.is_global stdlib.ipaddress.IPv6Address.is_link_local stdlib.ipaddress.IPv6Address.is_loopback stdlib.ipaddress.IPv6Address.is_multicast stdlib.ipaddress.IPv6Address.is_private stdlib.ipaddress.IPv6Address.is_reserved stdlib.ipaddress.IPv6Address.is_site_local stdlib.ipaddress.IPv6Address.is_unspecified stdlib.ipaddress.IPv6Address.max_prefixlen stdlib.ipaddress.IPv6Address.packed stdlib.ipaddress.IPv6Address.reverse_pointer stdlib.ipaddress.IPv6Address.scope_id stdlib.ipaddress.IPv6Address.sixtofour stdlib.ipaddress.IPv6Address.teredo stdlib.ipaddress.IPv6Address.version stdlib.ipaddress.IPv6Interface.compressed stdlib.ipaddress.IPv6Interface.exploded stdlib.ipaddress.IPv6Interface.ip stdlib.ipaddress.IPv6Interface.ipv4_mapped stdlib.ipaddress.IPv6Interface.is_global stdlib.ipaddress.IPv6Interface.is_link_local stdlib.ipaddress.IPv6Interface.is_loopback stdlib.ipaddress.IPv6Interface.is_multicast stdlib.ipaddress.IPv6Interface.is_private stdlib.ipaddress.IPv6Interface.is_reserved stdlib.ipaddress.IPv6Interface.is_site_local stdlib.ipaddress.IPv6Interface.is_unspecified stdlib.ipaddress.IPv6Interface.max_prefixlen stdlib.ipaddress.IPv6Interface.packed stdlib.ipaddress.IPv6Interface.reverse_pointer stdlib.ipaddress.IPv6Interface.scope_id stdlib.ipaddress.IPv6Interface.sixtofour stdlib.ipaddress.IPv6Interface.teredo stdlib.ipaddress.IPv6Interface.version stdlib.ipaddress.IPv6Interface.with_hostmask stdlib.ipaddress.IPv6Interface.with_netmask stdlib.ipaddress.IPv6Interface.with_prefixlen stdlib.ipaddress.IPv6Network.compressed stdlib.ipaddress.IPv6Network.exploded stdlib.ipaddress.IPv6Network.is_global stdlib.ipaddress.IPv6Network.is_link_local stdlib.ipaddress.IPv6Network.is_loopback stdlib.ipaddress.IPv6Network.is_multicast stdlib.ipaddress.IPv6Network.is_private stdlib.ipaddress.IPv6Network.is_reserved stdlib.ipaddress.IPv6Network.is_site_local stdlib.ipaddress.IPv6Network.is_unspecified stdlib.ipaddress.IPv6Network.max_prefixlen stdlib.ipaddress.IPv6Network.num_addresses stdlib.ipaddress.IPv6Network.prefixlen stdlib.ipaddress.IPv6Network.reverse_pointer stdlib.ipaddress.IPv6Network.version stdlib.ipaddress.IPv6Network.with_hostmask stdlib.ipaddress.IPv6Network.with_netmask stdlib.ipaddress.IPv6Network.with_prefixlen
import ipaddress as ip


def flags(value):
    print(value.version, value.max_prefixlen, value.compressed, value.exploded)
    print(value.is_global, value.is_private, value.is_loopback, value.is_multicast,
          value.is_unspecified, value.is_reserved, value.is_link_local)
    if value.version == 6:
        print(value.is_site_local)


def reverse(value):
    try:
        print(value.reverse_pointer)
    except ValueError as error:
        print(type(error).__name__, str(error))


def address(value):
    flags(value)
    print(value.packed)
    reverse(value)
    if value.version == 6:
        print(value.scope_id, value.ipv4_mapped, value.sixtofour, value.teredo)
    else:
        try:
            print(value.ipv6_mapped)
        except ValueError as error:
            print(type(error).__name__, str(error))


for item in (ip.IPv4Address('192.0.2.1'), ip.IPv6Address('::ffff:192.0.2.1')):
    address(item)
print(ip.v6_int_to_packed(513))
for item in (ip.IPv4Interface('10.0.1.3/16'), ip.IPv6Interface('2001:db8::a/64')):
    address(item)
    print(item.ip, item.with_hostmask, item.with_netmask, item.with_prefixlen)
for net in (ip.IPv4Network('192.0.2.0/24'), ip.IPv6Network('2001:db8::/64')):
    flags(net)
    print(net.broadcast_address, net.hostmask, net.num_addresses, net.prefixlen,
          net.with_hostmask, net.with_netmask, net.with_prefixlen)
    reverse(net)
