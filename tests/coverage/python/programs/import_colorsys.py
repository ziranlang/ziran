# Covers: stdlib.colorsys stdlib.colorsys.hls_to_rgb stdlib.colorsys.hsv_to_rgb stdlib.colorsys.rgb_to_hls stdlib.colorsys.rgb_to_hsv stdlib.colorsys.rgb_to_yiq stdlib.colorsys.yiq_to_rgb
import colorsys

def rounded(values):
    return tuple(format(value, '.10f') for value in values)

for rgb in [(0, 0, 0), (1, 1, 1), (1, 0, 0), (0.2, 0.4, 0.4), (0.9, 0.1, 0.7)]:
    for forward, reverse in [(colorsys.rgb_to_hsv, colorsys.hsv_to_rgb),
                             (colorsys.rgb_to_hls, colorsys.hls_to_rgb),
                             (colorsys.rgb_to_yiq, colorsys.yiq_to_rgb)]:
        value = forward(*rgb)
        print(rounded(value), rounded(reverse(*value)))
print(rounded(colorsys.yiq_to_rgb(0.5, 2, -2)))
print(rounded(colorsys.hsv_to_rgb(-0.2, 0.5, 0.8)))
print(rounded(colorsys.rgb_to_hsv(r=0.2, g=0.4, b=0.4)))
for operation in [lambda: colorsys.rgb_to_hsv(0.2, 0.4, b=0.4, r=0.2),
                  lambda: colorsys.rgb_to_hsv(0.2, 0.4, 0.4, unknown=1)]:
    try:
        operation()
    except TypeError:
        print('invalid color argument rejected')
