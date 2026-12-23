"""Python links its dictionary code when a package can return a dictionary."""
import made
import marked

d = made.make()
d["b"] = 2.5
print(d, type(d).__name__, len(d), d == {"a": 1, "b": 2.5}, d.get("z", 7))
d = marked.load()
d["z"] = [1]
print(d, type(d).__name__, d["b"]["c"], sorted(d), "q" in d)
