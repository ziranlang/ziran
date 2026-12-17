import colorsys

h, s, v = colorsys.rgb_to_hsv(1.0, 0.0, 128 / 255)
r, g, b = colorsys.hsv_to_rgb(h, s, v)
digits = "0123456789abcdef"

def hex2(channel):
    value = int(round(channel * 255))
    return digits[value // 16] + digits[value % 16]

print("#" + hex2(r) + hex2(g) + hex2(b))
