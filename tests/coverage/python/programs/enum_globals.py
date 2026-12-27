# Covers: stdlib.enum.IntFlag stdlib.enum.global_enum stdlib.enum.global_enum_repr stdlib.enum.global_flag_repr stdlib.enum.global_str stdlib.enum.pickle_by_enum_name stdlib.enum.pickle_by_global_name
import enum as e


class Item(e.Enum):
    PEN = 1
    NIB = 1
    INK = 2


class Style(e.IntFlag):
    BOLD = 1
    ITALIC = 2


print(e.global_enum_repr(Item.NIB), e.global_str(Item.INK))
for style in (Style.BOLD, Style(3), Style(0), Style(9), Style(8)):
    print(e.global_flag_repr(style), e.global_str(style))
func, args = e.pickle_by_enum_name(Item.NIB, 4)
print(func is getattr, args[0] is Item, args[1], func(*args) is Item.PEN)
print(e.pickle_by_global_name(Item.NIB, 4))
print(e.global_enum(Item) is Item, repr(Item.INK), str(Item.NIB))
print(PEN is Item.PEN, NIB is PEN, INK is Item.INK)
print(e.global_enum(Style) is Style, repr(Style(3)), str(Style.ITALIC))
print(BOLD is Style.BOLD, ITALIC is Style.ITALIC)
