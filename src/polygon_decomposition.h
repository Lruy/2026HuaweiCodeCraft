#pragma once

#include "geometry.h"

#include <vector>

std::vector<Polygon> TriangulateEarClipping(const Polygon& polygon);
std::vector<Polygon> MergeTrianglesHertelMehlhorn(const std::vector<Polygon>& triangles);
std::vector<Polygon> DecomposeToConvexPieces(const Polygon& polygon);
