# Covers: ClassDef Attribute MatMult
class Vector:
    def __init__(self, x, y):
        self.x, self.y = x, y
    def __matmul__(self, other):
        return self.x * other.x + self.y * other.y
v = Vector(3, 4)
v.y += 2
print(v @ Vector(4, -1), v.x, v.y)
