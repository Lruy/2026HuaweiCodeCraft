#pragma once

#include "complex_polygon.h"
#include "geometry.h"
#include "segment_bvh.h"

#include <vector>

ComplexPolygon MakeComplexPolygonFromPolygon(const Polygon& polygon);
ComplexPolygon UnionAllConvexPolygons(const std::vector<Polygon>& pieces);
ComplexPolygon UnionPair(const ComplexPolygon& lhs, const ComplexPolygon& rhs);
bool ComplexPolygonContainsStrict(const ComplexPolygon& polygon, const Vector2D& point);
bool ConvexPolygonsUnionContainsStrict(const std::vector<Polygon>& polygons, const Vector2D& point);
std::vector<BoundarySegment> BuildUnionBoundarySegments(const std::vector<Polygon>& polygons);
