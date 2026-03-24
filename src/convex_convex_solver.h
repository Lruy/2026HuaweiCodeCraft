#pragma once

#include "geometry.h"

class ConvexConvexSolver {
public:
    ConvexConvexSolver(Polygon polygon1, Polygon polygon2);

    void PreProcess();
    Vector2D Solve(const Vector2D& vec) const;

private:
    Polygon polygon1_;
    Polygon polygon2_;
    Polygon nfp_;
};
