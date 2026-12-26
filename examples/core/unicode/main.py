import binding as unicode

print(unicode.transform("Straße", 4))
print(unicode.transform("Å", 1))
print(unicode.boundaries("ÅB", 0)[1])
print(unicode.visualOrder("אב", -1)[0])
