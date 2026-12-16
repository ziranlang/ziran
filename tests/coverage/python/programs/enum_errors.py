# Covers: stdlib.enum
from enum import Enum, unique

class Shape(Enum):
    SQUARE = 'square'
    CIRCLE = 'circle'

try:
    Shape('absent')
except ValueError as e:
    print(str(e))
try:
    Shape['missing']
except KeyError as e:
    print(str(e))
try:
    Shape.__members__['TRIANGLE'] = Shape.CIRCLE
except TypeError as e:
    print(str(e))
try:
    @unique
    class Broken(Enum):
        A = 1
        B = 1
        C = 1
except ValueError as e:
    print(str(e))
try:
    Shape.CIRCLE = 12
except AttributeError as e:
    print(str(e))
