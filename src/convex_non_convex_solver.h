#pragma once

#include "complex_polygon.h"
#include "geometry.h"
#include "segment_bvh.h"

#include <vector>

class ConvexNonConvexSolver {
public:
    ConvexNonConvexSolver(Polygon polygon1, Polygon polygon2, bool polygon1_is_convex, bool polygon2_is_convex);

    void PreProcess();
    Vector2D Solve(const Vector2D& vec) const;

private:
    Polygon polygon1_;
    Polygon polygon2_;
    bool polygon1_is_convex_;
    bool polygon2_is_convex_;
    bool preprocess_successful_;
    ComplexPolygon nfp_union_;
    std::vector<Polygon> nfp_pieces_;
    SegmentBVH boundary_bvh_;
};
