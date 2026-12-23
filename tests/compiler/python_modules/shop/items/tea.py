from ..prices import Price
from .. import KINDS
import shop.prices as listed


class Tea(Price):
    """Hot."""
    kinds = KINDS

    def __init__(self):
        super().__init__(listed.TABLE['tea'])
