import binding as m
m.start("10.0.0.1", "fd00::1")
sock = m.udpBind("fd00::1", 9000)
m.udpSend(sock, "fd00::1", 9000, "00ff41")
m.poll(0)
print(m.receive(sock))
m.closeEndpoint(sock)
