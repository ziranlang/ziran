local rpc = require("rpc.reply")

local response = rpc.revisionReply('{"status":"ok","data":{"revision":"r2"}}')
if response.status == "ok" then
  print(response.revision)
end
print(rpc.revisionReply("not json").status)
