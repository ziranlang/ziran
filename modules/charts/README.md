# Charts

Optional TSX charts backed by ordinary CSS and the optional SVG renderer. Import
`BarChart` from `charts/bars`, `ValueChart` from `charts/values`, or `LineChart`
from `charts/lines`. Geometry and series helpers have no UI dependency.

All three chart types show point labels on hover. Value charts choose the nearest
point, weighting horizontal distance more strongly for scatter plots and using
individual bar centers for grouped bars. Line charts inspect points and line
segments within 14 pixels. Distributions include zero-valued slots.

Tapping a point or activating it from the keyboard pins its label. Escape or an
outside press dismisses it. Leaving a chart clears transient hover labels while
preserving pinned labels. Hover does not change the app's selected point or write
preferences. Line-chart arrow keys, Home/End and accessible activation retain
their existing selection behavior.

Labels use the shared `ui/tooltip` component: noninteractive manual HTML popovers
with `role="tooltip"`, sized and positioned through measured bounds. They stay
inside the chart and viewport without intercepting pointer input or taking
keyboard focus. Content remains ordinary wrapping text, including Unicode.
Repeated movement over the same point skips an unchanged view refresh. None of
this adds a service or instructions to headless ZX programs.
