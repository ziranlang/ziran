-- A program that ends itself while its output line is not finished.
print("before")
local steps = coroutine.wrap(function()
  coroutine.yield(1)
  os.exit(true)
end)
io.write("part", steps())
steps()
print("after")
