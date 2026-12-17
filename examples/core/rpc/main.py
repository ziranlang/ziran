import binding as rpc

response = rpc.revisionReply('{"status":"ok","data":{"revision":"r2"}}')
if response.status == "ok":
    print(response.revision)
print(rpc.revisionReply("not json").status)
