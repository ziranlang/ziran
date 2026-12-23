-- Parts of the engine that only a name put together at run time reaches.
local function join(...)
  return table.concat({ ... })
end
local function show(name, run)
  local results = { pcall(run) }
  for i = 1, #results do
    results[i] = tostring(results[i])
  end
  print(name, table.concat(results, " "))
end
local words = "one two three"
show("format", function()
  return _G[join("str", "ing")][join("for", "mat")]("%5.2f|%x|%q", 3.14159, 255, "a\nb")
end)
show("gsub", function()
  return words[join("gs", "ub")](words, "%w+", string.upper)
end)
show("rep", function()
  return words[join("re", "p")]("ab", 3)
end)
show("byte", function()
  return words[join("by", "te")](words, 1, 3)
end)
show("sort", function()
  local list = { 5, 3, 9, 1 }
  table[join("so", "rt")](list, function(a, b)
    return a > b
  end)
  return table.concat(list, ",")
end)
show("insert", function()
  local list = { 1, 2 }
  table[join("in", "sert")](list, 1, 7)
  return _G[join("un", "pack")](list)
end)
show("math", function()
  return math[join("fm", "od")](7, 4), math[join("at", "an2")](1, 2), math[join("lde", "xp")](3, 4)
end)
show("bits", function()
  return bit[join("bx", "or")](5, 3), bit[join("to", "hex")](255)
end)
show("meta", function()
  local object = setmetatable({}, {
    [join("__", "index")] = function(_, key)
      return key .. "!"
    end,
    [join("__", "call")] = function(_, x)
      return x * 2
    end,
  })
  return object[join("a", "b")], object(21)
end)
show("select", function()
  return _G[join("sel", "ect")]("#", 1, nil, 3)
end)
show("load", function()
  return _G[join("load", "string")]("return ('x'):rep(3), math.floor(7 / 2), #{1, 2}")()
end)
show("missing", function()
  return words[join("no", "thing")](words)
end)
