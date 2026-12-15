# Covers: package.PIL
from PIL import Image
print(Image.new('RGB', (3, 2), (20, 50, 90)).getpixel((1, 1)))
image = Image.new('RGBA', (4, 3), (7, 8, 9, 10))
image.putpixel((-1, -1), (11, 12, 13, 14))
print(image.mode, image.size, image.getpixel((3, 2)), image.getpixel((0, 0)))
print(Image.new('L', (2, 1), 220).getpixel((0, 0)))
try:
    image.getpixel((4, 1))
except IndexError:
    print('out of bounds')
