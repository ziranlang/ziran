-- Without a word of JavaScript in the program, nothing has JavaScript's names.
local own, text = { a = 1 }, "s"
for _, name in ipairs({ "constructor", "toString", "valueOf", "__proto__", "hasOwnProperty" }) do
  print(name, own[name], text[name])
end
