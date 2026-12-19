local function pack(...) return ... end
local function check(...)
  assert(select('#', ...) == 4)
  local a, b, c, d = ...
  assert(a == 'head' and b == 12 and c == nil and d == 34)
end
check('head', pack(12, nil, 34))
assert(select('#', pack()) == 0)
local function tail(...) return pack(...) end
check(tail('head', 12, nil, 34))
-- Short calls must preserve both the count and order of expanded arguments.
local function describe(...) return select('#', ...), ... end
local empty = describe()
local single, missing = describe(nil)
local pair, left, right = describe(pack(1, 2))
local triple, a, b, c = describe(7, pack(nil, 9))
assert(empty == 0 and single == 1 and missing == nil)
assert(pair == 2 and left == 1 and right == 2)
assert(triple == 3 and a == 7 and b == nil and c == 9)
assert((describe(7, nil, 9)) == 3 and (pack()) == nil)
local function verify_three(count, first, second, third)
  assert(count == 3 and first == 7 and second == nil and third == 9)
end
verify_three(describe(pack(7, nil, 9)))
verify_three(describe(7, nil, pack(9)))
verify_three(describe(7, nil, 9, pack()))
local zero, absent = describe(pack())
assert(zero == 0 and absent == nil)
assert((describe(7, 8, pack(9, 10))) == 4)
assert((describe(pack(1, 2, 3, 4))) == 4)
assert((describe(1, 2, 3, 4, 5)) == 5)
assert((string.find('abc', 'b', 1)) == 2)
local obj = {value = 5}
function obj:read(n, ...) return self.value + n, ... end
local function invoke(receiver, ...) return receiver:read(...) end
local x, y, z = invoke(obj, 7, nil, 34)
assert(x == 12 and y == nil and z == 34)
local values = {tag = 'ok', 'head', pack(12, nil, 34)}
assert(values.tag == 'ok')
check(values[1], values[2], values[3], values[4])
local callable = setmetatable({offset = 7}, {
  __call = function(self, n) return self.offset + n end
})
assert(callable(5) == 12)
-- The same method must support a single result, all results and a tail call.
assert((obj:read(3, 8)) == 8)
local first, second, third = obj:read(4, nil, 6)
assert(first == 9 and second == nil and third == 6)
local function find_tail(s) return string.find(s, 'b') end
local start, finish = find_tail('abc')
assert(start == 2 and finish == 2)
local function bad_call() local missing = nil; return missing(1) end
assert(not pcall(bad_call))
-- Exercise argument coercion after the scratch buffer held a longer number.
local function numeric(s) return s + 0 end
assert(numeric('123456789.125') == 123456789.125)
assert(numeric('0.0') == 0 and numeric('-0e10') == 0)
assert(numeric('1e18') == 1e18 and numeric('1e-18') == 1e-18)
assert(numeric(' .5 ') == 0.5 and numeric('2.5') == 2.5)
assert(not pcall(numeric, '.'))
print('PASS Lua argument lists and method receivers')
