import binding as i18n

translate = i18n.createI18n(["hello|Hello\n", "hello|Hola\n"])
print(translate(0, "hello"))
print(translate(1, "hello"))
