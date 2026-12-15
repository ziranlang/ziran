# Covers: package.PIL
from PIL import Image
print(Image.new('RGB', (3, 2), (20, 50, 90)).getpixel((1, 1)))
