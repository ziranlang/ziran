from PIL import Image

gray = Image.new('L', (2, 1), 256)
gray.putpixel((0, 0), -1)
print(list(gray.tobytes()))
la = Image.new('LA', (2, 1), 0x12345678)
print(list(la.getpixel((1, 0))))
la.putpixel((0, 0), (-3,))
print(list(la.tobytes()))
rgba = Image.new('RGBA', (1, 1), (0x12345678,))
print(list(rgba.getpixel((0, 0))))
try:
    rgba.putpixel((0, 0), (1, 2, 3, 4, 5))
except TypeError:
    print(['TypeError', list(rgba.getpixel((0, 0)))])
