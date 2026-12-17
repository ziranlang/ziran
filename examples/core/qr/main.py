import binding as qr

code = qr.encode("Ziran core", "M")
if code.ok:
    print(code.size)
    print(code.modules.length)
else:
    print(code.error)
