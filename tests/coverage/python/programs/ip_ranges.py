# Covers: stdlib.ipaddress
# Calls: stdlib.ipaddress.IPv4Network.address_exclude stdlib.ipaddress.IPv4Network.compare_networks stdlib.ipaddress.IPv4Network.subnets stdlib.ipaddress.IPv4Network.supernet_of stdlib.ipaddress.IPv6Network.address_exclude stdlib.ipaddress.IPv6Network.compare_networks stdlib.ipaddress.IPv6Network.subnets stdlib.ipaddress.IPv6Network.supernet_of stdlib.ipaddress.collapse_addresses stdlib.ipaddress.ip_address stdlib.ipaddress.ip_network stdlib.ipaddress.summarize_address_range
from ipaddress import ip_address, ip_network, summarize_address_range, collapse_addresses

for a, b in [('192.0.2.3', '192.0.2.21'), ('2001:db8::2', '2001:db8::10')]:
    print(list(summarize_address_range(ip_address(a), ip_address(b))))
for src in ['10.0.0.0/24', '2001:db8::/64']:
    net = ip_network(src)
    parts = list(net.subnets(prefixlen_diff=2))
    print(parts, list(collapse_addresses(reversed(parts))))
    print(parts[0].supernet(), parts[3].subnet_of(net), net.supernet_of(parts[1]), parts[1].overlaps(parts[0]))
    print(list(net.address_exclude(parts[2])))
    print(net.compare_networks(parts[0]), net.compare_networks(net))
print(list(collapse_addresses([ip_address('192.0.2.2'), ip_network('192.0.2.0/31'), ip_address('192.0.2.3')])))
