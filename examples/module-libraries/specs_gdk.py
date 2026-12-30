CASES = {
    'gtk3/gdk': [
        ('hints = {"min_width":320,"min_height":240,"width_inc":8,"height_inc":16}', None),
        ('size = m.gdk_window_constrain_size(hints, 34, 643, 123)', None),
        ('size.width', 640),
        ('size.height', 240),
        ('m.gdk_window_constrain_size(hints, 0, 643, 123).width', 643),
    ],
}
