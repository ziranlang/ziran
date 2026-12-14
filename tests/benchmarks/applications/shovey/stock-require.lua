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

-- Native providers resolve the runner symbols from the global namespace.
local ffi = require("ffi")
local base = love.filesystem.getSourceBaseDirectory()
local library = base .. "/shovey.so"
local runtime = ffi.load(library, true)
local open = assert(package.loadlib(library, "luaopen_shovey"))
local providers, close = open(base .. "/shovey/build/shovey-runtime/launch.json",
                              base .. "/providers.zx")
for _, name in ipairs({"ziran/crypto/sha256", "ziran/http/text", "game/i18n/localize", "game/i18n/catalogs", "waozi/entity/hosted",
                       "ziran/love/ui", "game/platform.ts", "game/island_guest.ts"}) do
  package.loaded[name] = assert(providers[name], name)
end

-- LÖVE 11.5 has synchronous Linux saves. Sync files and directories on the
-- game's explicit flush, and route legacy full-path mounts to the provider.
ffi.cdef[[int open(const char *, int, ...); int fsync(int); int close(int);]]
local fs = love.filesystem
local function sync(path)
  if fs.getInfo(path, "directory") then
    for _, child in ipairs(fs.getDirectoryItems(path)) do
      local file = path == "" and child or path .. "/" .. child
      if fs.getRealDirectory(file) == fs.getSaveDirectory() and not sync(file) then
        return false
      end
    end
  end
  local fd = ffi.C.open(fs.getSaveDirectory() .. "/" .. path, 0)
  if fd < 0 then return false end
  local ok = ffi.C.fsync(fd) == 0
  return ffi.C.close(fd) == 0 and ok
end
function fs.flush() return sync("") end
function fs.isReady() return fs.getIdentity() ~= nil end
function fs.isMissing(path) return fs.isReady() and fs.getInfo(path) == nil end
local mounts = {}
function fs.mountFullPath(path, point, ...)
  local ok = providers.filesystem.mountFullPath(path, point, ...)
  if ok then mounts[point] = path end
  return ok
end
function fs.unmountFullPath(path)
  local ok = providers.filesystem.unmountFullPath(path)
  if ok then
    for point, mounted in pairs(mounts) do
      if mounted == path then mounts[point] = nil end
    end
  end
  return ok
end
for _, method in ipairs({"read", "getInfo", "getDirectoryItems"}) do
  local stock = fs[method]
  fs[method] = function(path, ...)
    if next(mounts) and mounts[path:match("^[^/]+")] then
      return providers.filesystem[method](path, ...)
    end
    return stock(path, ...)
  end
end
love.system.getPreferredLocales = providers.system.getPreferredLocales

-- A failed reference must exit immediately, without an interactive error screen.
function love.errorhandler(message)
  print(debug.traceback(tostring(message), 2))
  return function() return 1 end
end
function love.quit()
  if runtime then close() end
end
