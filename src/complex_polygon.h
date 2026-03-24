#pragma once

#include "geometry.h"

#include <vector>

struct Ring {
    std::vector<Vector2D> vertices;
};

struct ComplexPolygon {
    std::vector<Ring> outer_rings;
    std::vector<Ring> hole_rings;
};
