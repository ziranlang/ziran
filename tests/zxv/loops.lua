-- for ... in: iterators, changes, control flow, errors, coroutines and captures.
local function try(f, ...)
  local message = select(2, pcall(f, ...))
  print(type(message) == "table" and "a table" or message)
end
for _, make in ipairs({ipairs, pairs}) do
  for _, t in ipairs({{}, {1}, {1, 2, 3}, {1, nil, 3}, {nil, 2}, {a = 1}, {1, 2, a = 3}, {[0] = 0, 1}, {[1.5] = 1, [-1] = 2}, {[1] = false, [2] = false}}) do
    local sum, n = 0, 0
    for k, v in make(t) do n = n + 1 if type(k) == "number" then sum = sum + k * 10 end if type(v) == "number" then sum = sum + v end end
    io.write(n, "/", sum, " ")
  end print()
end
-- removing, changing and adding
local t = {} for i = 1, 100 do t["k" .. i] = i end
local n = 0 for k, v in pairs(t) do t[k] = nil n = n + v end print(n, next(t))
for i = 1, 50 do t[i] = i t["k" .. i] = i end n = 0 for k, v in pairs(t) do t[k] = v * 2 n = n + v end print(n)
n = 0 for k, v in pairs(t) do n = n + v if type(k) == "string" then t[k] = nil end collectgarbage("step") end print(n, #t)
n = 0 for k in pairs(t) do for j in pairs(t) do n = n + 1 end end print(n)
n = 0 for k in pairs(t) do for j in pairs({a = 1, b = 2}) do n = n + 1 end end print(n)
t = {1, 2, 3} for i, v in ipairs(t) do table.remove(t, 1) io.write(i, ":", v, " ") end print(#t)
t = {1} for i, v in ipairs(t) do if i < 200 then t[#t + 1] = i end n = i end print(n, #t)
t = {x = 1} for k in pairs(t) do t[k] = nil t[k] = 5 break end print(t.x)
-- control flow
for i, v in ipairs({5, 6, 7}) do if v == 6 then goto continue end io.write(v, " ") ::continue:: end print()
for i, v in pairs({5, 6, 7}) do if v == 7 then break end io.write(v, " ") end print()
local function find(t, x) for i, v in ipairs(t) do if v == x then return i, v end end return nil, "none" end print(find({4, 5, 6}, 5)) print(find({}, 5))
local function tail(t) for i, v in ipairs(t) do return tostring(v) end end print(tail({9}))
-- captures and changed loop variables
local fs = {} for k, v in pairs({10, 20, 30}) do fs[k] = function(d) v = v + d k = k + 1 return k, v end end print(fs[1](1)) print(fs[1](1)) print(fs[2](5)) print(fs[3](0))
for i, v in ipairs({1, 2, 3}) do i = i + 100 v = nil io.write(tostring(i), tostring(v), " ") end print()
-- coroutines inside loops
local co = coroutine.wrap(function(t) for i, v in ipairs(t) do for k, w in pairs({v, v * 2}) do coroutine.yield(i, k, w) end end return "end" end)
local other = coroutine.wrap(function() for k, v in pairs({7, 8, 9}) do coroutine.yield(k, v) end end)
print(co({1, 2})) print(other()) print(co()) print(other()) print(co()) print(co()) print(other()) print(co())
local function gen(n) return coroutine.wrap(function() for i = 1, n do coroutine.yield(i, -i, i * i) end end) end
for a, b, c, d in gen(3) do for x, y in gen(2) do io.write(a, b, c, tostring(d), x, y, " ") end end print()
-- own iterators
local function range(n) return function(s, i) if i < s then return i + 1, i * 2, "third" end end, n, 0 end
for i, v, w, x in range(3) do io.write(i, v, w, tostring(x), " ") end print()
for v in setmetatable({}, {__call = function(self, s, c) c = (c or 0) + 1 if c < 4 then return c end end}) do io.write(v, " ") end print()
for a in function() return nil, 1 end do print("never") end for a, b in function(_, c) if c == nil then return false, 2 end end do print(a, b) end
for k, v in next, {1, 2} do io.write(k, v, " ") end for k, v in next, {1, 2, 3}, 1 do io.write(k, v, " ") end print()
local step, s, c = ipairs({3, 4, 5}) for i, v in step, s, 1 do io.write(i, v, " ") end for i, v in step, s, 1.5 do io.write(tostring(i), " ") end for i, v in step, s, "1" do io.write(i, v, " ") end for i, v in step, s, -1 do io.write(tostring(i), " ") end print()
local proxy = setmetatable({}, {__index = function(_, k) return "x" end}) for i in ipairs(proxy) do print("proxy") end for i in step, proxy, 0 do print("proxy") break end
-- errors
try(function() for k in pairs(nil) do end end) try(function() for k in ipairs(nil) do end end) try(function() for k in pairs() do end end) try(function() local x for k in pairs(x) do end end) try(function() for k in pairs(5) do end end)
try(function() for k in nil do end end) try(function() for k in {} do end end) try(function() for k in "s" do end end) try(function() local it for k in it do end end)
try(function() for k in next, nil do end end) try(function() for k in next do end end) try(function() for k in next, {}, "q" do end end) try(function() for k in next, {1, 2}, 9 do end end) try(function() for k in step, nil, 0 do end end) try(function() for k in step, {}, nil do end end) try(function() for k in step, {}, "z" do end end)
try(function()
  for i, v in ipairs({1, 2}) do
    if i == 2 then
      local bad = v.x.y
    end
  end
end)
try(function()
  for k, v in pairs({a = 1}) do
    error("here " .. k)
  end
end)
try(function() for i in function() error("in step") end do end end) try(function() for i in function() error({}) end do end end) try(function() for i in function() local q = nil + 1 end do end end)
print((debug.traceback("tb"):gsub("\n%s*", " | ")))
for i in function(_, i) if i == nil then print((debug.traceback("step"):gsub("\n%s*", " | "))) return 1 end end do end
for _, v in ipairs({1}) do print(debug.getinfo(1, "l").currentline, (debug.traceback("body"):gsub("\n%s*", " | "))) end
-- replaced functions
local ip, nx = ipairs, next ipairs = pairs n = 0 for k in ipairs({a = 1, 2}) do n = n + 1 end print(n) ipairs = ip next = function() return nil end n = 0 for k in pairs({1, 2}) do n = n + 1 end print(n) next = nx
-- text keys written and read back, numbers as keys, large tables
t = {["é"] = 1, [2^53] = 2, [-0.5] = 3, [true] = 4} n = 0 for k, v in pairs(t) do assert(t[k] == v) n = n + v end print(n)
t = {} for i = 1, 3000 do t[i % 2 == 0 and i or "s" .. i] = i end n = 0 for k, v in pairs(t) do n = n + v end print(n)
