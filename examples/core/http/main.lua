local http = require("http.text")
local proc = require("process.process")

local request = http.start(table.torecord({
  url = "https://ziran-lang.org/core",
  method = "GET",
  headers = table.array(),
  body = "",
  timeout = 10000,
  maxBytes = 524288
}))
if request.state ~= "started" then
  print(request.state)
  return
end
local response = http.poll(request.id)
while response.state == "pending" do
  proc.sleep(10)
  response = http.poll(request.id)
end
if response.state == "done" then
  print(response.status)
else
  print(response.state)
end
