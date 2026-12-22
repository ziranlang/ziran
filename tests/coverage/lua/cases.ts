// Cases marked with a reference adapt assertions from the official Lua 5.1
// test suite (https://www.lua.org/tests/lua5.1-tests.tar.gz):
//
// Copyright (C) 1994-2012 Lua.org, PUC-Rio.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// Each case is an independent program. The official interpreter's standard
// output and exit status are the expected result.

export type Case = {
  id: string;
  feature: string;
  reference?: string;
  environment?: Record<string, string>;
  source: string;
};

const lua = String.raw;

// Pure Lua 5.1 reference implementation of the documented LuaJIT BitOp
// semantics (http://bitop.luajit.org/api.html, pinned in inventory.json).
// The stock interpreter that produces each case's expected output has no bit
// library, so the oracle builds the documented behavior from first principles
// and the provider's native bit library must reproduce it on every backend.
const bitReference = lua`
if not bit then
  local function norm(x)
    x = x % 4294967296
    if x >= 2147483648 then x = x - 4294967296 end
    return x
  end
  local function uns(x) return x % 4294967296 end
  local function band2(a, b)
    local r, w = 0, 1
    for i = 1, 32 do
      if a % 2 == 1 and b % 2 == 1 then r = r + w end
      a = (a - a % 2) / 2
      b = (b - b % 2) / 2
      w = w * 2
    end
    return r
  end
  local function bor2(a, b)
    local r, w = 0, 1
    for i = 1, 32 do
      if a % 2 == 1 or b % 2 == 1 then r = r + w end
      a = (a - a % 2) / 2
      b = (b - b % 2) / 2
      w = w * 2
    end
    return r
  end
  local function bxor2(a, b)
    local r, w = 0, 1
    for i = 1, 32 do
      if (a % 2 == 1) ~= (b % 2 == 1) then r = r + w end
      a = (a - a % 2) / 2
      b = (b - b % 2) / 2
      w = w * 2
    end
    return r
  end
  local function fold(f, t)
    local r = t[1]
    for i = 2, #t do r = f(r, t[i]) end
    return r
  end
  bit = {
    tobit = function(x) return norm(x) end,
    bnot = function(x) return norm(4294967295 - uns(x)) end,
    band = function(...) return norm(fold(band2, {...})) end,
    bor = function(...) return norm(fold(bor2, {...})) end,
    bxor = function(...) return norm(fold(bxor2, {...})) end,
    lshift = function(x, n)
      local u, s = uns(x), n % 32
      return norm((u % 2 ^ (32 - s)) * 2 ^ s)
    end,
    rshift = function(x, n) return norm(math.floor(uns(x) / 2 ^ (n % 32))) end,
    arshift = function(x, n) return norm(math.floor(norm(x) / 2 ^ (n % 32))) end,
    rol = function(x, n)
      local u, s = uns(x), n % 32
      if s == 0 then return norm(u) end
      return norm((u % 2 ^ (32 - s)) * 2 ^ s + math.floor(u / 2 ^ (32 - s)))
    end,
    ror = function(x, n)
      local u, s = uns(x), n % 32
      if s == 0 then return norm(u) end
      return norm(math.floor(u / 2 ^ s) + (u % 2 ^ s) * 2 ^ (32 - s))
    end,
    bswap = function(x)
      local u = uns(x)
      return norm(math.floor(u / 16777216) + math.floor(u / 65536) % 256 * 256 +
        math.floor(u / 256) % 256 * 65536 + u % 256 * 16777216)
    end,
    tohex = function(x, n)
      local u = uns(x)
      local count = n or 8
      local upper = count < 0
      if upper then count = -count end
      -- LuaJIT 2.1 writes up to 254 digits: higher nibbles are zeros and a
      -- width below 8 keeps the low nibbles (tests/zx-image/lua_bit_reference.txt).
      if count > 254 then count = 254 end
      local out = {}
      local position = 1
      for i = count - 1, 0, -1 do
        local nibble = math.floor(u / 2 ^ (4 * i)) % 16
        if upper then
          out[position] = string.sub("0123456789ABCDEF", nibble + 1, nibble + 1)
        else
          out[position] = string.sub("0123456789abcdef", nibble + 1, nibble + 1)
        end
        position = position + 1
      end
      return table.concat(out)
    end
  }
end`;

export const cases: Case[] = [
  // Language sections.
  {
    id: "lexical-long-strings",
    feature: "language/2.1 Lexical Conventions",
    reference: "literals.lua",
    source: lua`
local a = [==[
alo]]
x]==]
print(a, #a)
print("\65\066\0677" == "ABC7", '\'' .. "\"", 0xff, 3e2, .5, 0x10)
-- comment
--[[ long
comment ]] print([[
first newline skipped]])`
  },
  {
    id: "values-types",
    feature: "language/2.2 Values and Types",
    source: lua`
print(type(nil), type(true), type(1), type("s"), type({}), type(print), type(coroutine.create(function() end)))`
  },
  {
    id: "coercion",
    feature: "language/2.2.1 Coercion",
    reference: "strings.lua",
    source: lua`
print("10" + 1, "3" * "4", 10 .. 20, "0x10" + 0, " 5 " * 2, 1e100 .. "")
print(pcall(function() return "a" + 1 end))`
  },
  {
    id: "variables",
    feature: "language/2.3 Variables",
    source: lua`
x = 1
local x = 2
do local x = 3 print(x) end
print(x, _G.x)
local t = {}
t.a = 4
t["b"] = 5
print(t.a + t.b)`
  },
  {
    id: "statements-sequence",
    feature: "language/2.4 Statements",
    source: lua`
local a = 1; local b = 2
a, b = b, a
print(a, b)`
  },
  {
    id: "chunks-varargs",
    feature: "language/2.4.1 Chunks",
    source: lua`
print(select("#", ...))
return 1`
  },
  {
    id: "blocks-scope",
    feature: "language/2.4.2 Blocks",
    source: lua`
local x = 1
do
  local x = x + 1
  print(x)
end
print(x)`
  },
  {
    id: "assignment-order",
    feature: "language/2.4.3 Assignment",
    reference: "attrib.lua",
    source: lua`
local i = 3
local a = {}
i, a[i] = i + 1, 20
print(i, a[3], a[4])
local x, y, z = 1, 2
print(x, y, z)
local p, q = (function() return 1, 2, 3 end)()
print(p, q)`
  },
  {
    id: "control-structures",
    feature: "language/2.4.4 Control Structures",
    source: lua`
local n = 0
while true do
  n = n + 1
  if n > 3 then break end
end
repeat local k = n; n = n - 1 until k < 3
print(n, 0 and "zero is true" or "false", nil and 1 or 2)`
  },
  {
    id: "for-numeric-float",
    feature: "language/2.4.5 For Statement",
    reference: "constructs.lua",
    source: lua`
local s = {}
for i = 1, 2, 0.5 do s[#s + 1] = i end
for i = 3, 1, -1 do s[#s + 1] = i end
for i = 1, 0 do s[#s + 1] = "never" end
print(table.concat(s, " "))
local f = {}
for i = 1, 3 do f[i] = function() return i end end
print(f[1](), f[2](), f[3]())`
  },
  {
    id: "call-statement",
    feature: "language/2.4.6 Function Calls as Statements",
    source: lua`
local function f() print("called") return 1, 2 end
f()`
  },
  {
    id: "local-declarations",
    feature: "language/2.4.7 Local Declarations",
    reference: "locals.lua",
    source: lua`
local a, b = 1
print(a, b)
local a = a and a + 10
print(a)
local function fact(n) if n <= 1 then return 1 end return n * fact(n - 1) end
print(fact(10))`
  },
  {
    id: "expressions-adjust",
    feature: "language/2.5 Expressions",
    source: lua`
local function f() return 1, 2, 3 end
print((f()))
print(f(), 10)
print(#{f()}, #{f(), 4}, #{(f())}, ({f()})[3])`
  },
  {
    id: "arithmetic",
    feature: "language/2.5.1 Arithmetic Operators",
    reference: "math.lua",
    source: lua`
print(7 % 3, -7 % 3, 7 % -3, -7 % -3, 5.5 % 2, 2 ^ 10, 2 ^ 0.5, -2 ^ 2, 7 / 2)
print(1 / 0, -1 / 0, 0 / 0 ~= 0 / 0, math.huge == 1 / 0)`
  },
  {
    id: "relational",
    feature: "language/2.5.2 Relational Operators",
    reference: "strings.lua",
    source: lua`
print(1 < 2, "a" < "b", "alo" < "alo1", "" < "a", "Z" < "a", 1 == 1.0, "1" == 1, {} == {})
print(pcall(function() return 1 < "2" end))`
  },
  {
    id: "logical",
    feature: "language/2.5.3 Logical Operators",
    source: lua`
print(10 or 20, 10 or error(), nil or "a", nil and 10, false and nil, false or nil, 10 and 20, not nil, not 0)`
  },
  {
    // Both "not" results reach the join as bools, with and without the
    // short circuit, even though the calls they negate are dynamic.
    id: "logical-not-call-results",
    feature: "language/2.5.3 Logical Operators",
    source: lua`
local held = {}
local function free(a, b)
  if held[b] then return false end
  return a < b
end
local function stuck(a, b)
  held[a] = true
  local blocked = not free(a, b) and not free(b, a)
  held[a] = nil
  return blocked
end
print(stuck(1, 2), stuck(2, 1), stuck(3, 3))`
  },
  {
    id: "concatenation",
    feature: "language/2.5.4 Concatenation",
    source: lua`
print("a" .. "b" .. 1 .. 2.5, 1 .. "")
print(pcall(function() return "a" .. {} end))`
  },
  {
    id: "length",
    feature: "language/2.5.5 The Length Operator",
    source: lua`
print(#"abc", #{1, 2, 3}, #{}, #{n = 1}, #"\0\0")`
  },
  {
    id: "precedence",
    feature: "language/2.5.6 Precedence",
    reference: "constructs.lua",
    source: lua`
print(2 ^ 3 ^ 2, -2 ^ 2, 2 + 3 * 4, (2 + 3) * 4, "a" .. "b" == "ab", not 1 == 2, 1 .. 2 .. 3)
print(2^-2 == 1/4 and -2^- -2 == - - -4, not nil and 2 and not(2>3 or 3<2))`
  },
  {
    id: "table-constructors",
    feature: "language/2.5.7 Table Constructors",
    reference: "nextvar.lua",
    source: lua`
local function f() return 3, 4 end
local t = {[1] = "x", "a", "b"; k = 1, f()}
print(t[1], t[2], t[3], t[4], t.k, #t)
local u = {f(), f()}
print(#u, u[1], u[2], u[3])`
  },
  {
    id: "function-calls",
    feature: "language/2.5.8 Function Calls",
    source: lua`
local o = {n = 5}
function o:get(k) return self.n + k end
print(o:get(1), o.get(o, 2))
print(string.upper "abc", type {})
local function tail(n) if n == 0 then return "done" end return tail(n - 1) end
print(tail(100000))`
  },
  {
    id: "function-definitions",
    feature: "language/2.5.9 Function Definitions",
    reference: "vararg.lua",
    source: lua`
local function f(a, ...) return a, select("#", ...), ... end
print(f(1, 2, nil, 4))
local function g(...) local a, b = ... return b end
print(g(5, 6))
t = {a = {}}
function t.a.b(x) return x * 2 end
print(t.a.b(21))`
  },
  {
    id: "visibility-upvalues",
    feature: "language/2.6 Visibility Rules",
    reference: "closure.lua",
    source: lua`
local a = {}
local x = 20
for i = 1, 3 do
  local y = 0
  a[i] = function() y = y + 1; return x + y end
end
print(a[1](), a[1](), a[2]())
x = 30
print(a[3]())`
  },
  {
    id: "error-handling",
    feature: "language/2.7 Error Handling",
    reference: "errors.lua",
    source: lua`
print(pcall(error, "msg", 0))
print(pcall(function() error("lvl") end))
print(pcall(function() error() end))
print(select(2, pcall(function() local x = nil; return x.y end)))
print(select(2, pcall(function() return undefinedglobal() end)))`
  },
  {
    id: "stack-overflow",
    feature: "language/2.7 Error Handling",
    source: lua`
local function deep(n) return 1 + deep(n + 1) end
local ok, e = pcall(deep, 0)
print(ok, type(e), e:find("stack overflow", 1, true) ~= nil, e:match("^[^:]+:(%d+):"))
print(xpcall(function() return deep(0) end, function(message) return "handled " .. type(message) end))
print(xpcall(function() return deep(0) end, function(message) return deep(0) end))
local co = coroutine.create(function() return deep(0) end)
ok, e = coroutine.resume(co)
print(ok, type(e), coroutine.status(co))`
  },
  {
    id: "library-error-messages",
    feature: "language/2.7 Error Handling",
    source: lua`
print(select(2, pcall(function() return math.floor("x") end)))
print(select(2, pcall(function() return setmetatable(1, {}) end)))
print(select(2, pcall(function() return ("x"):rep() end)))`
  },
  {
    id: "metatables-basic",
    feature: "language/2.8 Metatables",
    source: lua`
local mt = {}
local t = setmetatable({}, mt)
print(getmetatable(t) == mt, getmetatable("abc").__index == string, getmetatable(1))`
  },
  {
    id: "environments",
    feature: "language/2.9 Environments",
    source: lua`
local function f() return x end
x = "global"
setfenv(f, {x = "private"})
print(f(), x)`
  },
  {
    id: "garbage-collection-count",
    feature: "language/2.10 Garbage Collection",
    reference: "gc.lua",
    source: lua`
local before = collectgarbage("count")
do local t = {} for i = 1, 10000 do t[i] = {i} end end
collectgarbage()
print(type(before), collectgarbage("count") < before + 1000)`
  },
  {
    id: "gc-metamethod",
    feature: "language/2.10.1 Garbage-Collection Metamethods",
    reference: "gc.lua",
    source: lua`
local p = newproxy(true)
getmetatable(p).__gc = function() print("finalized") end
p = nil
collectgarbage()
collectgarbage()
print("end")`
  },
  {
    id: "weak-tables",
    feature: "language/2.10.2 Weak Tables",
    reference: "gc.lua",
    source: lua`
local w = setmetatable({}, {__mode = "k"})
w[{}] = 1
local keep = {}
w[keep] = 2
collectgarbage()
local n = 0
for k, v in pairs(w) do n = n + 1 end
print(n, w[keep])`
  },
  {
    id: "coroutines",
    feature: "language/2.11 Coroutines",
    source: lua`
local co = coroutine.create(function(a, b)
  print("co", a, b)
  local c = coroutine.yield(a + b)
  print("co", c)
  local d, e = coroutine.yield(a + b + c)
  print("co", d, e)
  return b, "end"
end)
print("main", coroutine.resume(co, 1, 10))
print("main", coroutine.resume(co, "r"))
print("main", coroutine.resume(co, "x", "y"))
print("main", coroutine.resume(co, "x", "y"))`
  },

  // Grammar alternatives.
  {
    id: "syntax-chunk-semicolons",
    feature: "syntax/chunk/{stat [;]} [laststat [;]]",
    source: lua`
local a = 1; print(a); do return; end`
  },
  {
    id: "syntax-block",
    feature: "syntax/block/chunk",
    source: lua`
do print("in block") end`
  },
  {
    id: "syntax-assignment",
    feature: "syntax/stat/varlist = explist",
    source: lua`
a, b, c = 1, 2
print(a, b, c)`
  },
  {
    id: "syntax-call-statement",
    feature: "syntax/stat/functioncall",
    source: lua`
print("statement")`
  },
  {
    id: "syntax-do",
    feature: "syntax/stat/do block end",
    source: lua`
do local x = 1 print(x) end`
  },
  {
    id: "syntax-while",
    feature: "syntax/stat/while exp do block end",
    source: lua`
local i = 0
while i < 5 do i = i + 2 end
print(i)`
  },
  {
    id: "syntax-repeat-scope",
    feature: "syntax/stat/repeat block until exp",
    source: lua`
local i = 0
repeat local done = i >= 3; i = i + 1 until done
print(i)`
  },
  {
    id: "syntax-if",
    feature: "syntax/stat/if exp then block {elseif exp then block} [else block] end",
    source: lua`
for _, v in ipairs({1, 2, 3}) do
  if v == 1 then print("one") elseif v == 2 then print("two") else print("other") end
end`
  },
  {
    id: "syntax-numeric-for",
    feature: "syntax/stat/for Name = exp , exp [, exp] do block end",
    source: lua`
local s = 0
for i = 10, 1, -3 do s = s + i end
print(s)`
  },
  {
    id: "syntax-generic-for",
    feature: "syntax/stat/for namelist in explist do block end",
    source: lua`
local function iter(limit, i) if i < limit then return i + 1, i * i end end
for i, sq in iter, 4, 0 do print(i, sq) end`
  },
  {
    id: "syntax-function-statement",
    feature: "syntax/stat/function funcname funcbody",
    source: lua`
function greet(n) return "hi " .. n end
print(greet("lua"))`
  },
  {
    id: "syntax-local-function",
    feature: "syntax/stat/local function Name funcbody",
    source: lua`
local function fib(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end
print(fib(20))`
  },
  {
    id: "syntax-local",
    feature: "syntax/stat/local namelist [= explist]",
    source: lua`
local a, b
local c, d = 1, 2, 3
print(a, b, c, d)`
  },
  {
    id: "syntax-return",
    feature: "syntax/laststat/return [explist]",
    source: lua`
local function f() return end
local function g() return 1, 2 end
print(select("#", f()), g())`
  },
  {
    id: "syntax-break",
    feature: "syntax/laststat/break",
    source: lua`
for i = 1, 10 do if i == 4 then break end print(i) end`
  },
  {
    id: "syntax-funcname-method",
    feature: "syntax/funcname/Name {. Name} [: Name]",
    source: lua`
a = {b = {}}
function a.b:c(x) return self == a.b, x end
print(a.b:c(7))`
  },
  {
    id: "syntax-varlist",
    feature: "syntax/varlist/var {, var}",
    source: lua`
local t = {}
t.x, t[1], y = 1, 2, 3
print(t.x, t[1], y)`
  },
  {
    id: "syntax-var-name",
    feature: "syntax/var/Name",
    source: lua`
_underscore1 = 5
print(_underscore1)`
  },
  {
    id: "syntax-var-index",
    feature: "syntax/var/prefixexp [ exp ]",
    source: lua`
local t = {[1.5] = "f", [true] = "b", ["k"] = "s"}
print(t[1.5], t[true], t["k"], t[2])`
  },
  {
    id: "syntax-var-field",
    feature: "syntax/var/prefixexp . Name",
    source: lua`
local t = {a = {b = {c = 3}}}
print(t.a.b.c)`
  },
  {
    id: "syntax-namelist",
    feature: "syntax/namelist/Name {, Name}",
    source: lua`
local a, b, c = 1, 2, 3
print(c, b, a)`
  },
  {
    id: "syntax-explist",
    feature: "syntax/explist/{exp ,} exp",
    source: lua`
print(1, "two", 3.0, nil, false)`
  },
  {
    id: "syntax-nil",
    feature: "syntax/exp/nil",
    source: lua`
print(nil, nil == false)`
  },
  {
    id: "syntax-false",
    feature: "syntax/exp/false",
    source: lua`
print(false, not false)`
  },
  {
    id: "syntax-true",
    feature: "syntax/exp/true",
    source: lua`
print(true, true == 1)`
  },
  {
    id: "syntax-number",
    feature: "syntax/exp/Number",
    reference: "literals.lua",
    source: lua`
print(3, 3.0, 3.1416, 314.16e-2, 0.31416E1, 0xff, 0x56, 1e308 * 10, 2^63, 123456789012)`
  },
  {
    id: "syntax-string",
    feature: "syntax/exp/String",
    reference: "literals.lua",
    source: lua`
print('single', "double \"q\"", "tab\tend", "a\
b", "\97\98\99", #"\0\1\2")`
  },
  {
    id: "syntax-vararg-expression",
    feature: "syntax/exp/...",
    source: lua`
local function f(...) local t = {...} return #t, (...) end
print(f(4, 5, 6))`
  },
  {
    id: "syntax-function-expression",
    feature: "syntax/exp/function",
    source: lua`
local sq = function(x) return x * x end
print(sq(9))`
  },
  {
    id: "syntax-prefix-expression",
    feature: "syntax/exp/prefixexp",
    source: lua`
local t = {f = function() return {g = 4} end}
print(t.f().g)`
  },
  {
    id: "syntax-table-expression",
    feature: "syntax/exp/tableconstructor",
    source: lua`
print(#{1, 2, 3, nil}, ({x = 1}).x)`
  },
  {
    id: "syntax-binary",
    feature: "syntax/exp/exp binop exp",
    source: lua`
print(1 + 2 - 3 * 4 / 5)`
  },
  {
    id: "syntax-unary",
    feature: "syntax/exp/unop exp",
    source: lua`
print(- -2, not not nil, #"abc", -(2))`
  },
  {
    id: "syntax-prefix-var",
    feature: "syntax/prefixexp/var",
    source: lua`
local v = "value"
print(v)`
  },
  {
    id: "syntax-prefix-call",
    feature: "syntax/prefixexp/functioncall",
    source: lua`
local function f() return function() return "inner" end end
print(f()())`
  },
  {
    id: "syntax-parenthesized",
    feature: "syntax/prefixexp/( exp )",
    source: lua`
local function f() return 1, 2 end
print((f()), ("s"):upper())`
  },
  {
    id: "syntax-call-args",
    feature: "syntax/functioncall/prefixexp args",
    source: lua`
print(math.max(3, 9, 2))`
  },
  {
    id: "syntax-method-call",
    feature: "syntax/functioncall/prefixexp : Name args",
    source: lua`
local s = "hello"
print(s:len(), s:sub(2, 3), ("%d"):format(5))`
  },
  {
    id: "syntax-args-parentheses",
    feature: "syntax/args/( [explist] )",
    source: lua`
print()
print(select("#"))`
  },
  {
    id: "syntax-args-table",
    feature: "syntax/args/tableconstructor",
    source: lua`
local function f(t) return t[1] + t.n end
print(f{1, n = 2})`
  },
  {
    id: "syntax-args-string",
    feature: "syntax/args/String",
    source: lua`
print "string argument"
print [[long argument]]`
  },
  {
    id: "syntax-anonymous-function",
    feature: "syntax/function/function funcbody",
    source: lua`
print((function(a, b) return a .. b end)("x", "y"))`
  },
  {
    id: "syntax-funcbody",
    feature: "syntax/funcbody/( [parlist] ) block end",
    source: lua`
local function f() end
print(f())`
  },
  {
    id: "syntax-parlist-names-vararg",
    feature: "syntax/parlist/namelist [, ...]",
    source: lua`
local function f(a, b, ...) return a, b, select("#", ...) end
print(f(1), f(1, 2, 3, 4))`
  },
  {
    id: "syntax-parlist-vararg",
    feature: "syntax/parlist/...",
    source: lua`
local function f(...) return select(2, ...) end
print(f("a", "b", "c"))`
  },
  {
    id: "syntax-table-constructor",
    feature: "syntax/tableconstructor/{ [fieldlist] }",
    source: lua`
local t = {}
print(next(t), #{ })`
  },
  {
    id: "syntax-fieldlist-trailing",
    feature: "syntax/fieldlist/field {fieldsep field} [fieldsep]",
    source: lua`
local t = {1, 2, 3,}
print(#t)`
  },
  {
    id: "syntax-field-bracket",
    feature: "syntax/field/[ exp ] = exp",
    source: lua`
local k = "key"
local t = {[k] = 1, [2 + 3] = 5}
print(t.key, t[5])`
  },
  {
    id: "syntax-field-name",
    feature: "syntax/field/Name = exp",
    source: lua`
local t = {alpha = 1, beta = "b"}
print(t.alpha, t.beta)`
  },
  {
    id: "syntax-field-positional",
    feature: "syntax/field/exp",
    source: lua`
local t = {"a", "b", [2] = "ignored"}
print(t[1], t[2])`
  },
  {
    id: "syntax-fieldsep-comma",
    feature: "syntax/fieldsep/,",
    source: lua`
print(#{1, 2})`
  },
  {
    id: "syntax-fieldsep-semicolon",
    feature: "syntax/fieldsep/;",
    source: lua`
local t = {1; 2; x = 3;}
print(#t, t.x)`
  },
  {
    id: "syntax-add",
    feature: "syntax/binop/+",
    source: lua`print(1 + 2, 0.1 + 0.2, "2" + 3)`
  },
  { id: "syntax-sub", feature: "syntax/binop/-", source: lua`print(5 - 7, 1 - 0.5)` },
  { id: "syntax-mul", feature: "syntax/binop/*", source: lua`print(6 * 7, -0.5 * 4)` },
  {
    id: "syntax-div",
    feature: "syntax/binop//",
    source: lua`print(1 / 3, 10 / 2, -1 / 0)`
  },
  {
    id: "syntax-pow",
    feature: "syntax/binop/^",
    source: lua`print(2 ^ 10, 9 ^ 0.5, 2 ^ -1)`
  },
  {
    id: "syntax-mod",
    feature: "syntax/binop/%",
    source: lua`print(10 % 3, -10 % 3, 5.25 % 1, 3 % math.huge)`
  },
  {
    id: "syntax-concat",
    feature: "syntax/binop/..",
    source: lua`print("a" .. "b", 1 .. 2)`
  },
  { id: "syntax-lt", feature: "syntax/binop/<", source: lua`print(1 < 2, "b" < "a")` },
  {
    id: "syntax-le",
    feature: "syntax/binop/<=",
    source: lua`print(2 <= 2, "a" <= "a")`
  },
  { id: "syntax-gt", feature: "syntax/binop/>", source: lua`print(3 > 2, "a" > "b")` },
  {
    id: "syntax-ge",
    feature: "syntax/binop/>=",
    source: lua`print(2 >= 3, "b" >= "b")`
  },
  {
    id: "syntax-eq",
    feature: "syntax/binop/==",
    source: lua`print(1 == 1, "1" == 1, nil == false)`
  },
  {
    id: "syntax-ne",
    feature: "syntax/binop/~=",
    source: lua`print(1 ~= 1, "a" ~= "b")`
  },
  {
    id: "syntax-and",
    feature: "syntax/binop/and",
    source: lua`print(1 and 2, nil and 2, false and nil)`
  },
  {
    id: "syntax-or",
    feature: "syntax/binop/or",
    source: lua`print(1 or 2, nil or 2, false or nil)`
  },
  {
    id: "syntax-negate",
    feature: "syntax/unop/-",
    source: lua`print(-3, -"2", -(-1))`
  },
  {
    id: "syntax-not",
    feature: "syntax/unop/not",
    source: lua`print(not 1, not nil, not false)`
  },
  {
    id: "syntax-length",
    feature: "syntax/unop/#",
    source: lua`print(#"four", #{1, 2})`
  },

  // Metamethods.
  {
    id: "metamethod-arithmetic",
    feature: "metamethods/__add",
    reference: "events.lua",
    source: lua`
local mt = {__add = function(a, b) return "add" end}
local t = setmetatable({}, mt)
print(t + 1, 1 + t, t + t)`
  },
  {
    id: "metamethod-sub",
    feature: "metamethods/__sub",
    source: lua`
local t = setmetatable({v = 5}, {__sub = function(a, b) return a.v - b end})
print(t - 2)`
  },
  {
    id: "metamethod-mul",
    feature: "metamethods/__mul",
    source: lua`
local t = setmetatable({}, {__mul = function(a, b) return type(a) .. type(b) end})
print(t * 2, 2 * t)`
  },
  {
    id: "metamethod-div",
    feature: "metamethods/__div",
    source: lua`
local t = setmetatable({}, {__div = function() return "div" end})
print(t / 2)`
  },
  {
    id: "metamethod-mod",
    feature: "metamethods/__mod",
    source: lua`
local t = setmetatable({}, {__mod = function() return "mod" end})
print(t % 2)`
  },
  {
    id: "metamethod-pow",
    feature: "metamethods/__pow",
    source: lua`
local t = setmetatable({}, {__pow = function(a, b) return "pow" end})
print(t ^ 2, 2 ^ t)`
  },
  {
    id: "metamethod-unm",
    feature: "metamethods/__unm",
    source: lua`
local t = setmetatable({}, {__unm = function() return "unm" end})
print(-t)`
  },
  {
    id: "metamethod-concat",
    feature: "metamethods/__concat",
    reference: "events.lua",
    source: lua`
local t = setmetatable({}, {__concat = function(a, b)
  return (type(a) == "table" and "T" or a) .. (type(b) == "table" and "T" or b)
end})
print(t .. "x", "x" .. t, 1 .. t .. 2)`
  },
  {
    id: "metamethod-len-userdata",
    feature: "metamethods/__len",
    source: lua`
local p = newproxy(true)
getmetatable(p).__len = function() return 42 end
print(#p, #setmetatable({1}, {__len = function() return 9 end}))`
  },
  {
    id: "metamethod-eq",
    feature: "metamethods/__eq",
    reference: "events.lua",
    source: lua`
local mt = {__eq = function(a, b) return a.v == b.v end}
local a, b = setmetatable({v = 1}, mt), setmetatable({v = 1}, mt)
local c = setmetatable({v = 1}, {__eq = function() return true end})
print(a == b, a ~= b, a == c, a == 1)`
  },
  {
    id: "metamethod-lt",
    feature: "metamethods/__lt",
    source: lua`
local mt = {__lt = function(a, b) return a.v < b.v end}
local a, b = setmetatable({v = 1}, mt), setmetatable({v = 2}, mt)
print(a < b, a > b, b < a)`
  },
  {
    id: "metamethod-le-fallback",
    feature: "metamethods/__le",
    source: lua`
local mt = {__lt = function(a, b) return a.v < b.v end}
local a, b = setmetatable({v = 1}, mt), setmetatable({v = 2}, mt)
print(a <= b, b <= a)
local m2 = {__le = function() return "yes" end}
print(setmetatable({}, m2) <= setmetatable({}, m2))`
  },
  {
    id: "metamethod-index",
    feature: "metamethods/__index",
    reference: "events.lua",
    source: lua`
local base = {a = 1}
local mid = setmetatable({b = 2}, {__index = base})
local t = setmetatable({}, {__index = mid})
local f = setmetatable({}, {__index = function(t, k) return k .. "!" end})
print(t.a, t.b, t.c, f.x, rawget(t, "a"))`
  },
  {
    id: "metamethod-newindex",
    feature: "metamethods/__newindex",
    reference: "events.lua",
    source: lua`
local store = {}
local t = setmetatable({}, {__newindex = store})
t.a = 1
local log = setmetatable({}, {__newindex = function(t, k, v) rawset(t, k, v * 2) end})
log.x = 5
log.x = 7
print(rawget(t, "a"), store.a, log.x)`
  },
  {
    id: "metamethod-call",
    feature: "metamethods/__call",
    source: lua`
local t = setmetatable({}, {__call = function(self, a, b) return a + b, self end})
local r, s = t(1, 2)
print(r, s == t)`
  },
  {
    id: "metamethod-gc",
    feature: "metamethods/__gc",
    source: lua`
do
  local p = newproxy(true)
  getmetatable(p).__gc = function() print("gc ran") end
end
collectgarbage()
print("after")`
  },
  {
    id: "metamethod-mode-values",
    feature: "metamethods/__mode",
    reference: "gc.lua",
    source: lua`
local t = setmetatable({}, {__mode = "v"})
t[1] = {}
t[2] = "string stays"
collectgarbage()
print(t[1], t[2])`
  },
  {
    id: "metamethod-metatable",
    feature: "metamethods/__metatable",
    source: lua`
local t = setmetatable({}, {__metatable = "locked"})
print(getmetatable(t), (pcall(setmetatable, t, {})))`
  },
  {
    id: "metamethod-tostring",
    feature: "metamethods/__tostring",
    source: lua`
local t = setmetatable({}, {__tostring = function() return "custom" end})
print(t, tostring(t))`
  },

  // Basic library.
  {
    id: "assert",
    feature: "library/assert",
    source: lua`print(assert(1, "m"), pcall(assert, false, "message"), pcall(assert, nil))`
  },
  {
    id: "collectgarbage",
    feature: "library/collectgarbage",
    source: lua`
print(collectgarbage("collect"), type(collectgarbage("count")), collectgarbage("step") ~= nil)`
  },
  {
    id: "dofile",
    feature: "library/dofile",
    source: lua`
local name = os.tmpname()
local f = io.open(name, "w")
f:write("return 1 + 1")
f:close()
print(dofile(name))
os.remove(name)`
  },
  {
    id: "error-levels",
    feature: "library/error",
    reference: "errors.lua",
    source: lua`
local function f() error("level2", 2) end
local ok, m = pcall(function() f() end)
print(ok, m)
print(pcall(error, {}) == false, select(2, pcall(error, 42)))`
  },
  {
    id: "global-table",
    feature: "library/_G",
    source: lua`x = 1 print(_G.x, _G._G == _G, _G.print == print)`
  },
  {
    id: "getfenv",
    feature: "library/getfenv",
    source: lua`print(getfenv() == _G, getfenv(print) == _G)`
  },
  {
    id: "getmetatable",
    feature: "library/getmetatable",
    source: lua`print(getmetatable({}), getmetatable("").__index == string)`
  },
  {
    id: "ipairs",
    feature: "library/ipairs",
    source: lua`
for i, v in ipairs({"a", "b", nil, "d"}) do print(i, v) end`
  },
  {
    id: "load",
    feature: "library/load",
    source: lua`
local parts = {"return ", "40 + 2"}
local i = 0
local f = load(function() i = i + 1 return parts[i] end)
print(f())`
  },
  {
    id: "loadfile",
    feature: "library/loadfile",
    source: lua`
local name = os.tmpname()
local f = io.open(name, "w")
f:write("return ...")
f:close()
print(loadfile(name)(7, 8))
os.remove(name)`
  },
  {
    id: "loadstring",
    feature: "library/loadstring",
    source: lua`print(loadstring("return 1 + 2")(), loadstring("syntax error here"))`
  },
  {
    id: "next",
    feature: "library/next",
    source: lua`
local t = {10}
print(next({}), next(t), next(t, 1))`
  },
  {
    id: "pairs",
    feature: "library/pairs",
    source: lua`
local t = {a = 1, b = 2, 3}
local keys = {}
for k, v in pairs(t) do keys[#keys + 1] = tostring(k) .. "=" .. v end
table.sort(keys)
print(table.concat(keys, ","))`
  },
  {
    id: "pcall",
    feature: "library/pcall",
    source: lua`print(pcall(function(...) return ... end, 1, 2), pcall(error))`
  },
  {
    id: "print",
    feature: "library/print",
    source: lua`print(1, nil, true, "s", 1.5, -0.0)`
  },
  {
    id: "rawequal",
    feature: "library/rawequal",
    source: lua`
local mt = {__eq = function() return true end}
local a, b = setmetatable({}, mt), setmetatable({}, mt)
print(a == b, rawequal(a, b), rawequal(a, a))`
  },
  {
    id: "rawget",
    feature: "library/rawget",
    source: lua`print(rawget(setmetatable({}, {__index = function() return 1 end}), "x"))`
  },
  {
    id: "rawset",
    feature: "library/rawset",
    source: lua`
local t = setmetatable({}, {__newindex = function() error("no") end})
print(rawset(t, "k", "v") == t, t.k)`
  },
  {
    id: "select",
    feature: "library/select",
    source: lua`print(select("#", nil, nil), select(2, "a", "b", "c"), select(-1, "a", "b"))`
  },
  {
    id: "setfenv",
    feature: "library/setfenv",
    source: lua`
local function f() return y end
setfenv(f, {y = 3})
print(f())`
  },
  {
    id: "setmetatable",
    feature: "library/setmetatable",
    source: lua`
local t = {}
print(setmetatable(t, nil) == t, (pcall(setmetatable, t, 1)))`
  },
  {
    id: "tonumber",
    feature: "library/tonumber",
    reference: "math.lua",
    source: lua`
print(tonumber("10"), tonumber("0x10"), tonumber("  1e1  "), tonumber("z", 36), tonumber("777", 8), tonumber("1e"), tonumber(""), tonumber("10", 2), tonumber(nil))`
  },
  {
    id: "tostring",
    feature: "library/tostring",
    source: lua`
print(tostring(1), tostring(1.5), tostring(nil), tostring(true), tostring(1e100), tostring(-0.0), tostring(2^53))`
  },
  {
    id: "type",
    feature: "library/type",
    source: lua`print(type(type), type(nil), (pcall(type)))`
  },
  {
    id: "unpack",
    feature: "library/unpack",
    source: lua`print(unpack({1, 2, 3})) print(unpack({1, 2, 3}, 2)) print(unpack({1, 2, 3}, 2, 5))`
  },
  { id: "version", feature: "library/_VERSION", source: lua`print(_VERSION)` },
  {
    id: "xpcall",
    feature: "library/xpcall",
    source: lua`
print(xpcall(function() error("bad", 0) end, function(m) return "handled " .. m end))
print(xpcall(function() return 1 end, print))`
  },

  // Coroutine library.
  {
    id: "coroutine-table",
    feature: "library/coroutine",
    source: lua`print(type(coroutine), type(coroutine.create))`
  },
  {
    id: "coroutine-create",
    feature: "library/coroutine.create",
    source: lua`print(type(coroutine.create(function() end)), (pcall(coroutine.create, 1)))`
  },
  {
    id: "coroutine-resume-dead",
    feature: "library/coroutine.resume",
    source: lua`
local co = coroutine.create(function() return 1 end)
print(coroutine.resume(co))
print(coroutine.resume(co))`
  },
  {
    id: "coroutine-running",
    feature: "library/coroutine.running",
    source: lua`
print(coroutine.running())
local co
co = coroutine.create(function() print(coroutine.running() == co) end)
coroutine.resume(co)`
  },
  {
    id: "coroutine-status",
    feature: "library/coroutine.status",
    source: lua`
local co
co = coroutine.create(function() print(coroutine.status(co)) coroutine.yield() end)
print(coroutine.status(co))
coroutine.resume(co)
print(coroutine.status(co))
coroutine.resume(co)
print(coroutine.status(co))`
  },
  {
    id: "coroutine-wrap",
    feature: "library/coroutine.wrap",
    source: lua`
local gen = coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i) end end)
print(gen(), gen(), gen())
local bad = coroutine.wrap(function() error("inside", 0) end)
print(pcall(bad))`
  },
  {
    id: "coroutine-yield-error",
    feature: "library/coroutine.yield",
    source: lua`
local co = coroutine.create(function() coroutine.yield(1, 2) error("after", 0) end)
print(coroutine.resume(co))
print(coroutine.resume(co))
print((pcall(coroutine.yield)))`
  },

  // Package library.
  {
    id: "package-table",
    feature: "library/package",
    source: lua`print(type(package), type(package.loaded))`
  },
  {
    id: "module",
    feature: "library/module",
    source: lua`
module("mymod", package.seeall)
function hello() return "hi" end
print(mymod.hello(), _M == mymod, _NAME)`
  },
  {
    id: "require-preload",
    feature: "library/require",
    source: lua`
package.preload.virtual = function(name) return {name = name} end
local m = require("virtual")
print(m.name, require("virtual") == m, package.loaded.virtual == m)
print(pcall(require, "definitely.missing.module") == false)`
  },
  {
    id: "package-cpath",
    feature: "library/package.cpath",
    source: lua`print(type(package.cpath))`
  },
  {
    id: "package-loaded",
    feature: "library/package.loaded",
    source: lua`print(package.loaded.string == string, package.loaded._G == _G)`
  },
  {
    id: "package-loaders",
    feature: "library/package.loaders",
    source: lua`print(type(package.loaders), #package.loaders)`
  },
  {
    id: "package-loadlib",
    feature: "library/package.loadlib",
    source: lua`print(type(package.loadlib))`
  },
  {
    id: "package-path",
    feature: "library/package.path",
    source: lua`print(type(package.path))`
  },
  {
    id: "package-lua-path-environment",
    feature: "library/LUA_PATH",
    environment: { LUA_PATH: "./coverage-env-?.lua" },
    source: lua`
print(package.path, package.path == os.getenv("LUA_PATH"))
local file = assert(io.open("coverage-env-probe.lua", "w"))
file:write("return {value = 42}")
file:close()
local name = "probe"
print(require(name).value)
assert(os.remove("coverage-env-probe.lua"))`
  },
  {
    id: "package-lua-path-default-expansion",
    feature: "library/LUA_PATH",
    environment: { LUA_PATH: "before;;after" },
    source: lua`
print(package.path)
assert(package.path:sub(1, 7) == "before;")
assert(package.path:sub(-6) == ";after")
assert(package.path:find("./?.lua", 1, true))
assert(not package.path:find(";;", 1, true))`
  },
  {
    id: "package-lua-path-empty",
    feature: "library/LUA_PATH",
    environment: { LUA_PATH: "" },
    source: lua`print(package.path == "", os.getenv("LUA_PATH") == "")`
  },
  {
    id: "package-lua-cpath-environment",
    feature: "library/LUA_CPATH",
    environment: { LUA_CPATH: "./coverage-env-?.so;./plugins/?.so" },
    source: lua`
print(package.cpath, package.cpath == os.getenv("LUA_CPATH"))
print(package.loaders[3]("coverage.env.missing"))`
  },
  {
    id: "package-lua-cpath-default-expansion",
    feature: "library/LUA_CPATH",
    environment: { LUA_CPATH: "before;;after" },
    source: lua`
print(package.cpath)
assert(package.cpath:sub(1, 7) == "before;")
assert(package.cpath:sub(-6) == ";after")
assert(package.cpath:find("./?.so", 1, true))
assert(not package.cpath:find(";;", 1, true))`
  },
  {
    id: "package-lua-cpath-empty",
    feature: "library/LUA_CPATH",
    environment: { LUA_CPATH: "" },
    source: lua`print(package.cpath == "", os.getenv("LUA_CPATH") == "")`
  },
  {
    id: "package-preload",
    feature: "library/package.preload",
    source: lua`print(type(package.preload))`
  },
  {
    id: "package-seeall",
    feature: "library/package.seeall",
    source: lua`
local m = {}
package.seeall(m)
print(getmetatable(m).__index == _G)`
  },

  // String library.
  {
    id: "string-table",
    feature: "library/string",
    source: lua`print(type(string), ("x").len == string.len)`
  },
  {
    id: "string-byte",
    feature: "library/string.byte",
    reference: "strings.lua",
    source: lua`
print(string.byte("a"), string.byte("\0\0alo\0x", -1), string.byte("ba", 2), string.byte("\n\n", 2, -1), string.byte(""), string.byte("hi", -3), string.byte("hi", 2, 1), string.byte("abc", 1, 3))`
  },
  {
    id: "string-char",
    feature: "library/string.char",
    reference: "strings.lua",
    source: lua`
print(string.char() == "", string.char(0, 255, 0) == "\0\255\0", string.char(72, 105))`
  },
  {
    id: "string-dump",
    feature: "library/string.dump",
    source: lua`print(type(string.dump(function() end)))`
  },
  {
    id: "string-find",
    feature: "library/string.find",
    reference: "strings.lua",
    source: lua`
print(string.find("123456789", "345"), string.find("1234567890123456789", "345", 4), string.find("1234567890123456789", ".45", -9))
print(string.find("", ""), string.find("", "aaa", 1), ("alo(.)alo"):find("(.)", 1, 1), string.find("hello world", "o (w)"))`
  },
  {
    id: "string-format",
    feature: "library/string.format",
    reference: "strings.lua",
    source: lua`
print(string.format("%5.2f|%d|%s|%q|%x|%X|%o|%e|%g|%c|%%", 3.14159, 42, "s", 'a "q"\n', 255, 255, 8, 12345.678, 0.0001, 65))
print(string.format("%-5s|%05d|%+d|% d|%.3s", "ab", 42, 5, 5, "abcdef"))`
  },
  {
    id: "string-gmatch",
    feature: "library/string.gmatch",
    reference: "pm.lua",
    source: lua`
for k, v in string.gmatch("from=world, to=Lua", "(%w+)=(%w+)") do print(k, v) end
local n = 0
for w in string.gmatch("one two three", "%a+") do n = n + 1 end
print(n)`
  },
  {
    id: "string-gsub",
    feature: "library/string.gsub",
    reference: "pm.lua",
    source: lua`
print(string.gsub("hello world", "(%w+)", "<%1>"))
print(string.gsub("hello world", "%w+", "%0 %0", 1))
print(string.gsub("abc", "%w", {a = "1", b = false}))
print(string.gsub("abc", "", "-"))
print(string.gsub("$name is $age", "%$(%w+)", function(k) return ({name = "Lua", age = 18})[k] end))`
  },
  {
    id: "string-len",
    feature: "library/string.len",
    reference: "strings.lua",
    source: lua`print(string.len(""), string.len("\0\0\0"), string.len("1234567890"))`
  },
  {
    id: "string-lower",
    feature: "library/string.lower",
    source: lua`print(string.lower("HeLLo 123 \0X") == "hello 123 \0x")`
  },
  {
    id: "string-match",
    feature: "library/string.match",
    reference: "pm.lua",
    source: lua`
print(string.match("key = value", "(%w+)%s*=%s*(%w+)"), string.match("abc", "()b()"), string.match("  trim  ", "^%s*(.-)%s*$") .. "|")
print(string.match("[[nested]]", "%b[]"), string.match("THE (quick) fox", "%f[%a]%a+"), string.match("x", "y"))`
  },
  {
    id: "string-rep",
    feature: "library/string.rep",
    source: lua`print(string.rep("ab", 3), string.rep("x", 0) == "", string.rep("", 5) == "")`
  },
  {
    id: "string-reverse",
    feature: "library/string.reverse",
    source: lua`print(string.reverse("abc"), string.reverse("") == "")`
  },
  {
    id: "string-sub",
    feature: "library/string.sub",
    reference: "strings.lua",
    source: lua`
print(string.sub("123456789", 2, 4), string.sub("123456789", 7), string.sub("123456789", 7, 6) == "", string.sub("123456789", -10, 10), string.sub("123456789", -4), string.sub("123456789", -6, -4))`
  },
  {
    id: "string-upper",
    feature: "library/string.upper",
    reference: "strings.lua",
    source: lua`print(string.upper("ab\0c") == "AB\0C", string.upper("mixed Case"))`
  },

  // Table library.
  {
    id: "table-table",
    feature: "library/table",
    source: lua`print(type(table), type(table.insert))`
  },
  {
    id: "table-concat",
    feature: "library/table.concat",
    reference: "strings.lua",
    source: lua`
print(table.concat({}, "x") == "", table.concat({1, 2, 3}), table.concat({1, 2, 3}, ", "), table.concat({"a", "b", "c"}, "-", 2, 3))
print((pcall(table.concat, {1, {}})))`
  },
  {
    id: "table-insert",
    feature: "library/table.insert",
    source: lua`
local t = {1, 2}
table.insert(t, 3)
table.insert(t, 1, 0)
print(table.concat(t, ","))`
  },
  {
    id: "table-maxn",
    feature: "library/table.maxn",
    source: lua`print(table.maxn({}), table.maxn({1, 2, [10] = 3, [2.5] = 1}))`
  },
  {
    id: "table-remove",
    feature: "library/table.remove",
    source: lua`
local t = {1, 2, 3, 4}
print(table.remove(t), table.remove(t, 1), table.concat(t, ","), table.remove({}))`
  },
  {
    id: "table-sort",
    feature: "library/table.sort",
    reference: "sort.lua",
    source: lua`
local t = {5, 2, 8, 1, 9, 3}
table.sort(t)
print(table.concat(t, ","))
table.sort(t, function(a, b) return a > b end)
print(table.concat(t, ","))
local s = {"banana", "apple", "Cherry"}
table.sort(s)
print(table.concat(s, ","))
print((pcall(table.sort, {1, "x"})))`
  },

  // Mathematical library.
  {
    id: "math-table",
    feature: "library/math",
    source: lua`print(type(math), type(math.sin))`
  },
  {
    id: "math-abs",
    feature: "library/math.abs",
    source: lua`print(math.abs(-3), math.abs(2.5), math.abs(-0.0))`
  },
  {
    id: "math-acos",
    feature: "library/math.acos",
    source: lua`print(math.acos(1), math.acos(0) * 2 == math.pi)`
  },
  {
    id: "math-asin",
    feature: "library/math.asin",
    source: lua`print(math.asin(0), math.asin(1) * 2 == math.pi)`
  },
  {
    id: "math-atan",
    feature: "library/math.atan",
    source: lua`print(math.atan(0), math.atan(1) * 4 == math.pi)`
  },
  {
    id: "math-atan2",
    feature: "library/math.atan2",
    source: lua`print(math.atan2(1, 1) * 4 == math.pi, math.atan2(0, -1) == math.pi, math.atan2(-1, 0))`
  },
  {
    id: "math-ceil",
    feature: "library/math.ceil",
    source: lua`print(math.ceil(3.2), math.ceil(-3.2), math.ceil(4))`
  },
  {
    id: "math-cos",
    feature: "library/math.cos",
    source: lua`print(math.cos(0), math.cos(math.pi))`
  },
  {
    id: "math-cosh",
    feature: "library/math.cosh",
    source: lua`print(math.cosh(0), string.format("%.6f", math.cosh(1)))`
  },
  {
    id: "math-deg",
    feature: "library/math.deg",
    source: lua`print(math.deg(math.pi), math.deg(0))`
  },
  {
    id: "math-exp",
    feature: "library/math.exp",
    source: lua`print(math.exp(0), string.format("%.10f", math.exp(1)))`
  },
  {
    id: "math-floor",
    feature: "library/math.floor",
    source: lua`print(math.floor(3.7), math.floor(-3.2), math.floor(5))`
  },
  {
    id: "math-fmod",
    feature: "library/math.fmod",
    source: lua`print(math.fmod(7, 3), math.fmod(-7, 3), math.fmod(5.5, 2))`
  },
  {
    id: "math-frexp",
    feature: "library/math.frexp",
    source: lua`print(math.frexp(8), math.frexp(0), math.frexp(-3))`
  },
  {
    id: "math-huge",
    feature: "library/math.huge",
    source: lua`print(math.huge, -math.huge, math.huge > 1e308)`
  },
  {
    id: "math-ldexp",
    feature: "library/math.ldexp",
    source: lua`print(math.ldexp(0.5, 4), math.ldexp(1, -1))`
  },
  {
    id: "math-log",
    feature: "library/math.log",
    source: lua`print(math.log(1), math.log(math.exp(2)), math.log(0))`
  },
  {
    id: "math-log10",
    feature: "library/math.log10",
    source: lua`print(math.log10(1000), math.log10(1))`
  },
  {
    id: "math-max",
    feature: "library/math.max",
    source: lua`print(math.max(1, 5, 3), math.max(-1), (pcall(math.max)))`
  },
  {
    id: "math-min",
    feature: "library/math.min",
    source: lua`print(math.min(1, 5, -3), math.min(2.5))`
  },
  {
    id: "math-modf",
    feature: "library/math.modf",
    source: lua`print(math.modf(3.7), math.modf(-3.7), math.modf(5))`
  },
  {
    id: "math-pi",
    feature: "library/math.pi",
    source: lua`print(math.pi, string.format("%.15f", math.pi))`
  },
  {
    id: "math-pow",
    feature: "library/math.pow",
    source: lua`print(math.pow(2, 8), math.pow(4, 0.5))`
  },
  {
    id: "math-rad",
    feature: "library/math.rad",
    source: lua`print(math.rad(180) == math.pi, math.rad(0))`
  },
  {
    id: "math-random",
    feature: "library/math.random",
    reference: "math.lua",
    source: lua`
local ok = true
for i = 1, 200 do
  local a, b, c = math.random(), math.random(5), math.random(3, 7)
  ok = ok and a >= 0 and a < 1 and b >= 1 and b <= 5 and b % 1 == 0 and c >= 3 and c <= 7
end
print(ok, (pcall(math.random, 2, 1)))`
  },
  {
    id: "math-randomseed",
    feature: "library/math.randomseed",
    source: lua`
math.randomseed(42)
local a = {math.random(100), math.random(100), math.random(100)}
math.randomseed(42)
print(a[1] == math.random(100), a[2] == math.random(100), a[3] == math.random(100))`
  },
  {
    id: "math-sin",
    feature: "library/math.sin",
    source: lua`print(math.sin(0), math.sin(math.pi / 2))`
  },
  {
    id: "math-sinh",
    feature: "library/math.sinh",
    source: lua`print(math.sinh(0), string.format("%.6f", math.sinh(1)))`
  },
  {
    id: "math-sqrt",
    feature: "library/math.sqrt",
    source: lua`print(math.sqrt(16), math.sqrt(2), math.sqrt(-1) ~= math.sqrt(-1))`
  },
  {
    id: "math-tan",
    feature: "library/math.tan",
    source: lua`print(math.tan(0), string.format("%.6f", math.tan(1)))`
  },
  {
    id: "math-tanh",
    feature: "library/math.tanh",
    source: lua`print(math.tanh(0), string.format("%.6f", math.tanh(1)))`
  },

  // Input and output library.
  {
    id: "io-table",
    feature: "library/io",
    source: lua`print(type(io), type(io.write))`
  },
  {
    id: "io-stdin",
    feature: "library/io.stdin",
    source: lua`print(io.type(io.stdin), io.stdin:read("*l"))`
  },
  {
    id: "io-stdout",
    feature: "library/io.stdout",
    source: lua`io.stdout:write("to stdout\n") print(io.type(io.stdout))`
  },
  {
    id: "io-stderr",
    feature: "library/io.stderr",
    source: lua`io.stderr:write("") print(io.type(io.stderr))`
  },
  {
    id: "io-close",
    feature: "library/io.close",
    source: lua`
local name = os.tmpname()
local f = io.open(name, "w")
print(io.close(f), io.type(f))
os.remove(name)`
  },
  {
    id: "io-flush",
    feature: "library/io.flush",
    source: lua`io.write("x") io.flush() print()`
  },
  {
    id: "io-input",
    feature: "library/io.input",
    source: lua`
local name = os.tmpname()
local f = io.open(name, "w") f:write("line one\nline two\n") f:close()
io.input(name)
print(io.read("*l"), io.read("*l"))
io.input():close()
os.remove(name)`
  },
  {
    id: "io-lines",
    feature: "library/io.lines",
    source: lua`
local name = os.tmpname()
local f = io.open(name, "w") f:write("a\nb\nc") f:close()
for line in io.lines(name) do print(line) end
os.remove(name)`
  },
  {
    id: "io-open",
    feature: "library/io.open",
    source: lua`
local name = os.tmpname()
local f = assert(io.open(name, "w"))
f:write("content")
f:close()
f = io.open(name, "r")
print(f:read("*a"))
f:close()
os.remove(name)
print(io.open("/nonexistent/path/file") == nil)`
  },
  {
    id: "io-output",
    feature: "library/io.output",
    source: lua`
local name = os.tmpname()
io.output(name)
io.write("written")
io.output():close()
io.output(io.stdout)
local f = io.open(name) print(f:read("*a")) f:close()
os.remove(name)`
  },
  {
    id: "io-popen",
    feature: "library/io.popen",
    source: lua`
local p = io.popen("echo popen")
print(p:read("*l"))
p:close()`
  },
  {
    id: "io-read",
    feature: "library/io.read",
    source: lua`print(io.read("*a") == "", io.read("*l"))`
  },
  {
    id: "io-tmpfile",
    feature: "library/io.tmpfile",
    source: lua`
local f = io.tmpfile()
f:write("temporary")
f:seek("set")
print(f:read("*a"))
f:close()`
  },
  {
    id: "io-type",
    feature: "library/io.type",
    source: lua`print(io.type(io.stdout), io.type(42), io.type({}))`
  },
  {
    id: "io-write",
    feature: "library/io.write",
    source: lua`io.write("a", 1, " ", 2.5, "\n")`
  },
  {
    id: "file-close",
    feature: "library/file:close",
    source: lua`
local f = io.tmpfile()
print(f:close(), pcall(f.read, f))`
  },
  {
    id: "file-flush",
    feature: "library/file:flush",
    source: lua`
local f = io.tmpfile()
f:write("x")
print(f:flush() == f)
f:close()`
  },
  {
    id: "file-lines",
    feature: "library/file:lines",
    source: lua`
local f = io.tmpfile()
f:write("1\n2\n3\n")
f:seek("set")
local sum = 0
for l in f:lines() do sum = sum + tonumber(l) end
print(sum)
f:close()`
  },
  {
    id: "file-read",
    feature: "library/file:read",
    source: lua`
local f = io.tmpfile()
f:write("12 3.5 rest of line\nnext\n")
f:seek("set")
print(f:read("*n", "*n", "*l", 2, "*a"))
f:close()`
  },
  {
    id: "file-seek",
    feature: "library/file:seek",
    source: lua`
local f = io.tmpfile()
f:write("0123456789")
print(f:seek(), f:seek("set", 2), f:read(3), f:seek("cur"), f:seek("end"))
f:close()`
  },
  {
    id: "file-setvbuf",
    feature: "library/file:setvbuf",
    source: lua`
local f = io.tmpfile()
print(f:setvbuf("no"), f:setvbuf("full", 1024), f:setvbuf("line"))
f:close()`
  },
  {
    id: "file-write",
    feature: "library/file:write",
    source: lua`
local f = io.tmpfile()
print(f:write("a", 1, 2.5) == f)
f:seek("set")
print(f:read("*a"))
f:close()`
  },

  // Operating system library.
  {
    id: "os-table",
    feature: "library/os",
    source: lua`print(type(os), type(os.time))`
  },
  {
    id: "os-clock",
    feature: "library/os.clock",
    source: lua`local c = os.clock() print(type(c), c >= 0)`
  },
  {
    id: "os-date",
    feature: "library/os.date",
    source: lua`
print(os.date("!%Y-%m-%d %H:%M:%S", 86400 * 365), os.date("!*t", 0).year, os.date("!%A %B", 0), type(os.date()))`
  },
  {
    id: "os-difftime",
    feature: "library/os.difftime",
    source: lua`print(os.difftime(10, 4), os.difftime(5, 5))`
  },
  {
    id: "os-execute",
    feature: "library/os.execute",
    source: lua`print(os.execute("exit 0"), os.execute() ~= 0)`
  },
  {
    id: "os-exit",
    feature: "library/os.exit",
    source: lua`print("before") os.exit(0) print("never")`
  },
  {
    id: "os-getenv",
    feature: "library/os.getenv",
    source: lua`print(type(os.getenv("PATH")), os.getenv("ZIRAN_COVERAGE_UNSET_VARIABLE"))`
  },
  {
    id: "os-remove",
    feature: "library/os.remove",
    source: lua`
local name = os.tmpname()
print(os.remove(name), os.remove(name) == nil)`
  },
  {
    id: "os-rename",
    feature: "library/os.rename",
    source: lua`
local a = os.tmpname()
local b = a .. ".renamed"
print(os.rename(a, b), os.remove(a) == nil, os.remove(b))`
  },
  {
    id: "os-setlocale",
    feature: "library/os.setlocale",
    source: lua`print(os.setlocale("C"), os.setlocale(nil, "numeric"))`
  },
  {
    id: "os-time",
    feature: "library/os.time",
    source: lua`
print(type(os.time()), os.time({year = 2000, month = 1, day = 1, hour = 12}) - os.time({year = 2000, month = 1, day = 2, hour = 12}))`
  },
  {
    id: "os-tmpname",
    feature: "library/os.tmpname",
    source: lua`
local n = os.tmpname()
print(type(n), #n > 0)
os.remove(n)`
  },

  // Debug library.
  {
    id: "debug-table",
    feature: "library/debug",
    source: lua`print(type(debug), type(debug.traceback))`
  },
  {
    id: "debug-debug",
    feature: "library/debug.debug",
    source: lua`debug.debug() print("after debug")`
  },
  {
    id: "debug-getfenv",
    feature: "library/debug.getfenv",
    source: lua`print(debug.getfenv(print) == _G)`
  },
  {
    id: "debug-gethook",
    feature: "library/debug.gethook",
    source: lua`print(debug.gethook())`
  },
  {
    id: "debug-getinfo",
    feature: "library/debug.getinfo",
    reference: "db.lua",
    source: lua`
local function f() return debug.getinfo(1, "nSl") end
local i = f()
print(i.currentline, i.what, i.short_src, debug.getinfo(print).what, debug.getinfo(100))`
  },
  {
    id: "debug-getlocal",
    feature: "library/debug.getlocal",
    source: lua`
local function f(a, b) local c = 3 print(debug.getlocal(1, 1)) print(debug.getlocal(1, 3)) end
f(1, 2)`
  },
  {
    id: "debug-getmetatable",
    feature: "library/debug.getmetatable",
    source: lua`
local t = setmetatable({}, {__metatable = "hidden", tag = 1})
print(getmetatable(t), debug.getmetatable(t).tag)`
  },
  {
    id: "debug-getregistry",
    feature: "library/debug.getregistry",
    source: lua`print(type(debug.getregistry()))`
  },
  {
    id: "debug-getupvalue",
    feature: "library/debug.getupvalue",
    source: lua`
local secret = 7
local function f() return secret end
print(debug.getupvalue(f, 1))`
  },
  {
    id: "debug-setfenv",
    feature: "library/debug.setfenv",
    source: lua`
local function f() return z end
debug.setfenv(f, {z = "set"})
print(f())`
  },
  {
    id: "debug-sethook",
    feature: "library/debug.sethook",
    source: lua`
local lines = 0
debug.sethook(function() lines = lines + 1 end, "l")
local x = 1
x = x + 1
debug.sethook()
print(lines > 0, debug.gethook())`
  },
  {
    id: "debug-setlocal",
    feature: "library/debug.setlocal",
    source: lua`
local function f() local v = 1 debug.setlocal(1, 1, 99) return v end
print(f())`
  },
  {
    id: "debug-setmetatable",
    feature: "library/debug.setmetatable",
    source: lua`
debug.setmetatable(10, {__index = {double = function(n) return n * 2 end}})
print((5):double())
debug.setmetatable(10, nil)`
  },
  {
    id: "debug-setupvalue",
    feature: "library/debug.setupvalue",
    source: lua`
local value = 1
local function f() return value end
print(debug.setupvalue(f, 1, 42), f())`
  },
  {
    id: "debug-traceback",
    feature: "library/debug.traceback",
    source: lua`
local t = debug.traceback("message")
print(t:match("^message\nstack traceback:\n") ~= nil, debug.traceback("x", 1):match("^x\nstack traceback:") ~= nil)`
  },
  // LuaJIT BitOp compatibility library, registered by the Lua provider on
  // every target. All operations normalize their inputs to signed 32-bit
  // integers and return signed results, per the pinned API reference.
  {
    id: "bit-table",
    feature: "library/bit",
    source: lua`${bitReference}
print(type(bit), type(bit.tobit), type(bit.tohex))`
  },
  {
    id: "bit-tobit",
    feature: "library/bit.tobit",
    source: lua`${bitReference}
print(bit.tobit(0xffffffff), bit.tobit(0xffffffff + 1), bit.tobit(2^40 + 1234), bit.tobit(-1), bit.tobit(0))`
  },
  {
    id: "bit-tohex",
    feature: "library/bit.tohex",
    source: lua`${bitReference}
print(bit.tohex(1), bit.tohex(-1), bit.tohex(0xffffffff), bit.tohex(-1, -8), bit.tohex(0x21, 4), bit.tohex(0x87654321, 4))
print(bit.tohex(255, 10), bit.tohex(0x1234, 2))`
  },
  {
    id: "bit-bnot",
    feature: "library/bit.bnot",
    source: lua`${bitReference}
print(bit.bnot(0), bit.bnot(-1), bit.bnot(0xffffffff), bit.tohex(bit.bnot(0x12345678)))`
  },
  {
    id: "bit-band",
    feature: "library/bit.band",
    source: lua`${bitReference}
print(bit.tohex(bit.band(0x12345678, 0xff)), bit.band(15, 7, 3), bit.band(0xf0f0, 0x0ff0, 0x1234))`
  },
  {
    id: "bit-bor",
    feature: "library/bit.bor",
    source: lua`${bitReference}
print(bit.bor(1, 2, 4, 8), bit.bor(0xa0, 0x0a))`
  },
  {
    id: "bit-bxor",
    feature: "library/bit.bxor",
    source: lua`${bitReference}
print(bit.tohex(bit.bxor(0xa5a5f0f0, 0xaa55ff00)), bit.bxor(1, 3, 7))`
  },
  {
    id: "bit-lshift",
    feature: "library/bit.lshift",
    source: lua`${bitReference}
print(bit.lshift(1, 0), bit.lshift(1, 8), bit.lshift(1, 40), bit.tohex(bit.lshift(0x87654321, 12)), bit.lshift(1, -1))`
  },
  {
    id: "bit-rshift",
    feature: "library/bit.rshift",
    source: lua`${bitReference}
print(bit.rshift(256, 8), bit.rshift(-256, 8), bit.tohex(bit.rshift(0x87654321, 12)), bit.rshift(-1, 1))`
  },
  {
    id: "bit-arshift",
    feature: "library/bit.arshift",
    source: lua`${bitReference}
print(bit.arshift(256, 8), bit.arshift(-256, 8), bit.tohex(bit.arshift(0x87654321, 12)), bit.arshift(-1, 31))`
  },
  {
    id: "bit-rol",
    feature: "library/bit.rol",
    source: lua`${bitReference}
print(bit.tohex(bit.rol(0x12345678, 12)), bit.tohex(bit.rol(0x12345678, 32)), bit.rol(1, -1))`
  },
  {
    id: "bit-ror",
    feature: "library/bit.ror",
    source: lua`${bitReference}
print(bit.tohex(bit.ror(0x12345678, 12)), bit.tohex(bit.ror(0x12345678, 32)))`
  },
  {
    id: "bit-bswap",
    feature: "library/bit.bswap",
    source: lua`${bitReference}
print(bit.tohex(bit.bswap(0x12345678)), bit.tohex(bit.bswap(0x78563412)))`
  }
];
