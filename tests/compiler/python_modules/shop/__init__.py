"""A package that names some of its parts."""
print('shop starts as', __name__)
from . import prices
from .prices import total as total_price
KINDS = ['tea', 'cake']
