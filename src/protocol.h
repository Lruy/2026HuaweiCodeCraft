#pragma once

#include "geometry.h"
#include "solver.h"

#include <iosfwd>
#include <vector>

bool ReadPolygons(std::istream& input, Polygon& polygon1, Polygon& polygon2);
bool ReadTestCases(std::istream& input, std::vector<Vector2D>& test_cases);
void SendOk(std::ostream& output);
void WriteAnswers(std::ostream& output, const Solver& solver, const std::vector<Vector2D>& test_cases);
