local function twice(value)
  return value * 2
end

local function greet(name)
  return "Hello, " .. name .. "!"
end

local function describe(name, value)
  return greet(name) .. " " .. twice(value)
end

return { twice = twice, greet = greet, describe = describe }
