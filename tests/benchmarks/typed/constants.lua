local sum = 0
for i = 0, 249999 do
  local seconds = 24 * 60 * 60
  sum = sum + i * (seconds / 60) + (1024 * 1024 - 1)
end
print(sum)
