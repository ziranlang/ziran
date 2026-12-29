# Covers: package.PIL
from PIL import Image

rgb = Image.new('RGB', (3, 2), 0x030201)
print([rgb.mode, rgb.width, rgb.height, rgb.size[0], rgb.size[1]])
print(list(rgb.getpixel((-3, -2))))
before = rgb.tobytes()
rgb.putpixel((-1, -1), (-5, 128, 300))
rgb.putpixel((0, 1), (9, 8, 7))
print(list(rgb.getpixel((2, 1))))
print(list(before))
print(list(rgb.tobytes()))
rgba = Image.new('RGBA', (2, 1), (5, 6, 7))
print(list(rgba.getpixel((0, 0))))
rgba.putpixel((1, 0), (1, 2, 3, 0))
print(list(rgba.tobytes()))
la = Image.new('LA', (1, 2), (13, 77))
la.putpixel((0, -2), (255, 0))
print(list(la.getpixel((0, 1))))
print(list(la.tobytes()))
gray = Image.new('L', (2, 1))
gray.putpixel((-1, 0), 231)
print([gray.getpixel((0, 0)), gray.getpixel((1, 0))])
print(list(Image.new('L', (0, 2)).tobytes()))
try:
    Image.new('L', (-1, 2))
except ValueError:
    print(['ValueError'])
try:
    Image.new('invalid', (1, 1))
except ValueError:
    print(['ValueError'])
try:
    rgb.getpixel((-4, 0))
except IndexError:
    print(['IndexError'])
try:
    rgb.putpixel((0, 2), (1, 2, 3))
except IndexError:
    print(['IndexError'])
try:
    rgb.putpixel((0, 0), (1, 2))
except TypeError:
    print(['TypeError'])
print(list(rgb.tobytes()))

empty = Image.new('RGBA', (0, 5))
print([gray.mode, la.mode, rgb.mode, empty.mode])
print([empty.width, la.width, rgb.width])
print([empty.height, gray.height, rgb.height])
print([list(empty.size), list(gray.size), list(la.size)])
