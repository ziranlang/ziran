local i18n = require("i18n.i18n")

local translate = i18n.createI18n(table.array("hello|Hello\n", "hello|Hola\n"))
print(translate(0, "hello"))
print(translate(1, "hello"))
