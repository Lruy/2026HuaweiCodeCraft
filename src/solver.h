#pragma once

#include "geometry.h"

class Solver {
public:
    Solver(Polygon polygon1, Polygon polygon2);

    void PreProcess();
    Vector2D Solve(const Vector2D& vec) const;

private:
    struct Projection {
        double min;
        double max;
    };

    Projection ProjectPolygon(const Polygon& poly, const Vector2D& axis) const;

    Polygon polygon1_;
    Polygon polygon2_;
};
