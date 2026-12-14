-- Stock LÖVE packaging only: bind source-relative imports to each Lua chunk.
-- A bound import still works in callbacks after the caller has returned or
-- tail-called another function. Canonical keys preserve require caching.
-- Other globals keep the normal chunk environment; no providers are replaced.
local stock_require = require

local function normalize(path)
  local parts = {}
  for part in path:gmatch("[^/]+") do
    if part == ".." then
      if #parts == 0 then
        error("Relative import leaves the game root: " .. path, 3)
      end
      parts[#parts] = nil
    elseif part ~= "." then
      parts[#parts + 1] = part
    end
  end
  return table.concat(parts, "/")
end

local function bound_require(directory)
  return function(name)
    if type(name) == "string" and (name:sub(1, 2) == "./" or name:sub(1, 3) == "../") then
      name = normalize(directory .. "/" .. name)
    end
    return stock_require(name)
  end
end

table.insert(package.loaders, 2, function(name)
  local file = name:gsub("%.", "/") .. ".lua"
  if not love.filesystem.getInfo(file, "file") then
    file = name:gsub("%.", "/") .. "/init.lua"
    if not love.filesystem.getInfo(file, "file") then
      return nil
    end
  end
  local chunk, err = love.filesystem.load(file)
  if not chunk then
    error(err, 0)
  end
  local parent = getfenv(chunk)
  local environment = setmetatable({
    require = bound_require(file:match("^(.*)/[^/]+$") or ""),
  }, {__index = parent, __newindex = parent})
  setfenv(chunk, environment)
  return chunk
end)

require = bound_require("")
