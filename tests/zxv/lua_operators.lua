-- Use parameters so both operands reach the dynamic operator entries.
local function length(t) return #t end
local fish = { 'gold', 'koi', 'minnow', length = 99 }
assert(length(fish) == 3 and length({}) == 0 and length('abc') == 3)
fish[3] = nil
assert(length(fish) == 2 and fish.length == 99)

local function check(a, b, eq, lt, le, gt, ge)
  assert((a == b) == eq and (a ~= b) == (not eq))
  assert((a < b) == lt and (a <= b) == le)
  assert((a > b) == gt and (a >= b) == ge)
end
check(-3, 4, false, true, true, false, false)
check(4, -3, false, false, false, true, true)
check(0, -0.0, true, false, true, false, true)
check(0 / 0, 0 / 0, false, false, false, false, false)
check(1 / 0, 2, false, false, false, true, true)
check('10', '2', false, true, true, false, false)
check('a\0b', 'a\0c', false, true, true, false, false)
assert(2 ~= '2' and false ~= nil and nil == nil)
assert(not pcall(function() return '2' < 3 end))

local function arithmetic(a, b)
  assert(a + b == -3 and a - b == -7 and a * b == -10)
  assert(a / b == -2.5 and a % b == 1 and a ^ b == 25)
end
arithmetic(-5, 2)
local function negate(n) return -n end
assert(negate(3) == -3 and negate('-5') == 5)
assert(not pcall(negate, 'invalid'))
arithmetic(' -5 ', 2)
arithmetic(-5, '2')
arithmetic('-5', '2')

local meta = {
  __eq = function(a, b) return a.n == b.n end,
  __lt = function(a, b) return a.n < b.n end,
  __add = function(a, b)
    -- Failed numeric coercion must leave both original operands intact.
    assert(type(a) == 'string' and a == '05')
    return b.n + 10
  end
}
local x = setmetatable({n = 1}, meta)
local y = setmetatable({n = 2}, meta)
local z = setmetatable({n = 1}, meta)
check(x, y, false, true, true, false, false)
check(x, z, true, false, true, false, true)
assert('05' + x == 11 and x ~= {n = 1})
local function truthy(v) if v then return true end return false end
assert(truthy(0) and truthy('') and truthy({}) and truthy(true))
assert(not truthy(false) and not truthy(nil))
local calls = 0
local function once() calls = calls + 1; return 0, false end
local handlers = {__eq = once, __lt = once}
local p, q = setmetatable({}, handlers), setmetatable({}, handlers)
assert(p == q and calls == 1)
assert(p < q and calls == 2)
assert(not (p <= q) and calls == 3)
print('PASS Lua numeric operators, coercion and metamethods')
