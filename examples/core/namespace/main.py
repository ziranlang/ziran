import binding as ns

result = ns.namespaceRequest(ns.record("op", "pwd"))
if result.ok:
    print(result.cwd)
else:
    print(result.message)
