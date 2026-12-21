local kind, rounds = tonumber(arg[1]), tonumber(arg[2])
local function fib(n)
  if n < 2 then return n end
  return fib(n - 1) + fib(n - 2)
end
if kind == 0 then io.write("Hello, world!\n"); return end
local sum, total, values = 0, 0, {}
for j = 0, 255 do values[j] = 0 end
local text = "portable ZX01"
if kind == 7 then
  local data = io.read("*a")
  for i = 1, #data do sum = (sum + string.byte(data, i)) % 65536 end
else
  for i = 0, rounds - 1 do
    if kind == 1 then sum = (sum + (i * 17 + 3) % 65536) % 65536
    elseif kind == 2 then total = total + (i % 32) * 0.125
    elseif kind == 3 then
      if i % 3 == 0 then sum = (sum + i) % 65536
      else sum = (sum + 65536 - i % 65536) % 65536 end
    elseif kind == 4 then sum = (sum + fib(10 + i % 3)) % 65536
    elseif kind == 5 then
      for j = 1, 13 do sum = (sum + string.byte(text, j)) % 65536 end
    elseif kind == 6 then
      values[i % 256] = i % 65536
      sum = (sum + values[(i * 7) % 256]) % 65536
    elseif kind == 8 then
      local p = {}
      for j = 0, 255 do p[j] = (i + j) % 65536 end
      for j = 0, 255 do sum = (sum + p[j]) % 65536 end
    end
  end
end
io.write(string.format("%.0f\n", kind == 2 and total * 8 or sum))
