-- How errors name the call, changed functions, and loops.
local function try(f, ...)
  local message = select(2, pcall(f, ...))
  print(type(message) == "table" and "a table" or message)
end
local floor, byte = math.floor, string.byte
try(function() math.floor("x") end) try(function() floor() end) try(function() return floor({}) end)
try(function() math.max(1, nil) end) try(function() math.max() end) try(function() math.random(0) end) try(function() math.random(3, 1) end) try(function() math.random(nil) end)
try(function() ("a"):foo() end) try(function() local s = "abc" s:rep({}) end) try(function() local s = "abc" s:byte({}) end) try(function() local s = "abc" s.x.y = 1 end)
try(function() local s = "abc" s:sub() end) try(function() string.sub() end) try(function() ("x"):bad(1, 2, 3, 4) end)
try(function() table.insert({}, 1, 2, 3) end) try(function() table.insert(1, 2) end) try(function() table.insert({}) end) try(function() table.remove(1) end) try(function() table.insert({}, "x", 2) end)
try(function() type() end) try(function() tostring() end) try(function() tonumber() end) try(function() tonumber("z", 99) end) try(function() rawget(1, 2) end) try(function() rawget({}) end) try(function() rawset({}, nil, 1) end) try(function() rawset({}, 0/0, 1) end)
try(function() setmetatable(1, {}) end) try(function() setmetatable({}, 1) end) try(function() setmetatable({}) end) try(function() setmetatable(setmetatable({}, {__metatable = 1}), {}) end)
try(function() next({}, "nokey") end) try(function() next(1) end) try(function() ipairs() end) try(function() ipairs(1) end) try(function() pairs(nil) end) try(function() unpack() end) try(function() unpack({}, 1, 1e8) end) try(function() select(0) end) try(function() select() end)
try(function() for i in 5 do end end) try(function() for i in nil do end end) try(function() local t = {} for i in t do end end) try(function() for i, v in ipairs({1, 2}) do error("body " .. i) end end) try(function() for k in pairs({a = 1}) do error({}) end end)
try(function() local f, t = ipairs({}) f(t, "x") end) try(function() local f, t = ipairs({}) f(t) end) try(function() local f = ipairs({}) f(1, 1) end) try(function() for k in next, {}, "zz" do end end)
try(string.rep) try(math.sin, "q") try(setmetatable, 1, 2) try(table.insert, nil, 2) try(ipairs) try(next)
print(xpcall(function() math.floor("x") end, function(m) return debug.traceback(m):gsub("0x%x+", "PTR"):gsub("\n%s*", " | ") end))
-- changed functions count at once
local old = math.floor math.floor = function() return "mine" end print(math.floor(2.5), floor(2.5)) math.floor = old print(math.floor(2.5))
local mt = getmetatable("") local index = mt.__index mt.__index = function(_, k) return function() return k end end print(("x"):anything(), ("x"):byte()) mt.__index = index print(("x"):byte())
string.byte = function() return "b" end print(("x"):byte(), byte("x")) string.byte = byte string.twice = function(s) return s .. s end print(("ab"):twice()) string.twice = nil print(pcall(function() return ("ab"):twice() end))
local ip = ipairs ipairs = function() return function(_, i) i = (i or 0) + 1 if i < 3 then return i, "own" end end end for i, v in ipairs({}) do print(i, v) end ipairs = ip
local pr = pairs pairs = function(t) return next, {z = 1} end for k, v in pairs({}) do print(k, v) end pairs = pr
-- text positions count UTF-8 bytes
for i = 1, 7 do io.write(tostring(("é😀x"):byte(i)), " ", (("%q"):format(("é😀x"):sub(i, i)):gsub("[\128-\255]", "?")), " ", #("é😀x"):sub(1, i), ";") end print()
print(string.byte("é", 1, 2)) print(#("é😀x"), ("é😀x"):sub(-1), string.byte("é😀x", -1), string.sub("é", 1, 2) == "é")
-- loops and changes during them
local t = {1, 2, 3} for i, v in ipairs(t) do if i == 1 then t[2] = nil end io.write(i, "=", v, " ") end print()
t = {1, 2} for i, v in ipairs(t) do if i < 5 then t[i + 2] = v * 10 end io.write(i, "=", v, " ") end print()
t = {a = 1, b = 2, c = 3} local n = 0 for k in pairs(t) do t[k] = nil n = n + 1 end print(n, next(t))
t = {1, 2, 3, x = 1} n = 0 for k, v in pairs(t) do t[k] = v + 1 n = n + v end print(n, t[1], t.x)
t = setmetatable({}, {__index = function(_, i) if i < 3 then return i end end}) for i, v in ipairs(t) do print("index", i, v) end
for i, v, extra in ipairs({7}) do print(i, v, extra) end for i in ipairs({7, 8}) do io.write(i, " ") end print()
for k, v in next, {5} do print(k, v) end for k, v in pairs({false, nil, 3}) do io.write(tostring(k), tostring(v), " ") end print()
local f, s, c = ipairs({4, 5}) print(f(s, c)) print(f(s, 1)) print(f(s, 2)) print(f(s, "1"))
local gen = coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i, i * i) end end) for a, b in gen do io.write(a, ":", b, " ") end print()
for a, b, c, d in function(_, x) x = (x or 0) + 1 if x < 3 then return x, nil, x + 1 end end do print(a, b, c, d) end
for w, x in ("a=1, b=2"):gmatch("(%w)=(%w)") do io.write(w, x, " ") end print()
local fs = {} for i, v in ipairs({"p", "q"}) do fs[i] = function() v = v .. i return v end end print(fs[1](), fs[1](), fs[2]())
for i, v in ipairs({1, 2, 3}) do i = i * 10 if v == 2 then break end io.write(i, " ") end print()
local function it(t) local i = 0 return function() i = i + 1 return t[i] end end for v in it({9, 8}) do io.write(v, " ") end print()
print(pcall(string.gsub, "a", "a", function() error("in cb", 0) end)) table.sort({3, 1, 2}, function(a, b) return a < b end)
print(select("#", pcall(table.insert, {}, 1)), select("#", table.insert({}, 1)), select("#", table.remove({})), select("#", table.remove({nil})))
print(debug.getinfo(math.floor).what, debug.getinfo(type).what, debug.getinfo(next).short_src, tostring(type):sub(1, 9), type(type))
