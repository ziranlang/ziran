local function depth(n)
  if n == 0 then
    error("bottom")
  end
  depth(n - 1)
  return n
end

print("start")
depth(2)
