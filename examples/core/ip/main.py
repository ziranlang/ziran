from binding import Ip

print(Ip.address("2001:0DB8:0:0::1"))
net = Ip.network("192.0.2.129/25")
if Ip.contains(net, "192.0.2.200"):
    print(net)
