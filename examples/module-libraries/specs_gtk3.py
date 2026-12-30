CASES = {
    'gtk3/view': [
        ("v = m.gtk_icon_view_new()", None),
        ("r = m.gtk3_rectangle(1, 2, 5, 6)", None),
        ("m.gtk3_append_row(v, [r])", 0),
        ("m.gtk_icon_view_get_item_at_pos(v, 1, 2).cell", 0),
        ("m.gtk_icon_view_select_path(v, 0)", None),
        ("m.gtk_icon_view_path_is_selected(v, 0)", True),
        ('m.gtk3_cell_intersects(3,3,1,1,0,0,4,4,0,6,8,2)', 1),
        ('m.gtk3_cell_intersects(4,4,2,2,0,0,4,4,0,6,8,2)', 0),
        ('m.gtk3_cell_intersects(7,7,1,1,0,0,4,4,0,6,8,2)', 1),
        ('m.gtk3_cell_intersects(1,1,0,1,0,0,4,4,0,6,8,2)', 0),
    ]
}
