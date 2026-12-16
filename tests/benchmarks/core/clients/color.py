import colorsys

for i in range(16):
    h, s, v = colorsys.rgb_to_hsv(i / 16, 0.75, 0.25)
    print(round(h * 3600), round(s * 1000), round(v * 1000))
