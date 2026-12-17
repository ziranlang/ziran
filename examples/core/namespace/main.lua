local ns = require("namespace.namespace")

local result = ns.namespaceRequest(table.torecord({ op = "pwd" }))
if result.ok then
  print(result.cwd)
else
  print(result.message)
end
