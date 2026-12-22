class E(Exception):
    def __str__(self): return "own"
raise E(1,2)
