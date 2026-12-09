#ifndef ZIRAN_UI_SVG_PATH_H
#define ZIRAN_UI_SVG_PATH_H
#include "svg.h"
/* Replace path points from SVG path data, flattening curves and arcs to the
 * supplied tolerance. */
void svg_path_parse(SvgPath *, const char *, double tolerance);
#endif
