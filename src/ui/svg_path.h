#ifndef ZIRAN_UI_SVG_PATH_H
#define ZIRAN_UI_SVG_PATH_H
#include "svg.h"
/* Replace path points, flattening elliptical arcs to the supplied tolerance. */
void svg_path_parse(SvgPath *, const char *, double tolerance);
#endif
