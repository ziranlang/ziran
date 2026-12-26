local Ip = require("ip.ip").Ip
print(Ip.address("2001:0DB8:0:0::1"))
local net = Ip.network("192.0.2.129/25")
if Ip.contains(net, "192.0.2.200") then
  print(net)
end
