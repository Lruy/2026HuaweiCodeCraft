#pragma once

#include "geometry.h"

Polygon ReflectPolygonAboutOrigin(const Polygon& polygon);
Polygon BuildConvexMinkowskiSum(const Polygon& polygon1, const Polygon& polygon2);
Polygon BuildConvexNFP(const Polygon& fixed_polygon, const Polygon& moving_polygon);
