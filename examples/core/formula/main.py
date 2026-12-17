import binding as formula

copy = formula.relocate("=A1*$B$2", 2, 1)
edit = formula.record("local", True, "rows", True, "start", 0, "count", 1)
print(formula.shiftReferences(copy, "Sales", edit))
