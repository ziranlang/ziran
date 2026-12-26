# Shared graphical units in link order. The SDK adds the ZX adapter, CSS,
# accessibility and platform providers when composing each graphical host.
LAYOUT_SRCS := src/ui/layout/box.c src/ui/layout/scene.c src/ui/layout/text.c
LAYOUT_SRCS += src/ui/layout/flex.c src/ui/layout/flex_column.c src/ui/layout/grid.c
LAYOUT_SRCS += src/ui/layout/scroll.c src/ui/layout/overlays.c src/ui/layout/controls.c
LAYOUT_SRCS += src/ui/layout/images.c src/ui/layout/node.c src/ui/layout/transform.c

SCENE3D_SRCS := src/ui/scene3d.c src/ui/scene3d_layout.c src/ui/scene3d_geometry.c
SCENE3D_SRCS += src/ui/scene3d_math.c src/ui/scene3d_color.c

UI_GRAPHICAL_SRCS := src/ui/text_input.c src/ui/text_layout.c src/ui/text_field.c
UI_GRAPHICAL_SRCS += src/ui/bidi.c src/ui/masks.c src/ui/select.c
UI_GRAPHICAL_SRCS += src/ui/choice.c src/ui/selection.c src/ui/range.c
UI_GRAPHICAL_SRCS += src/ui/range_values.c src/ui/fields.c src/ui/labels.c
UI_GRAPHICAL_SRCS += src/ui/bounds.c src/ui/scroll.c src/ui/glide.c
UI_GRAPHICAL_SRCS += src/ui/popover.c src/ui/tree.c src/ui/dialog.c
UI_GRAPHICAL_SRCS += src/ui/pointer.c src/ui/gauge.c src/ui/damage.c
UI_GRAPHICAL_SRCS += $(LAYOUT_SRCS) src/ui/svg.c src/ui/svg_path.c
UI_GRAPHICAL_SRCS += $(SCENE3D_SRCS)
