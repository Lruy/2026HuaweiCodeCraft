#include "protocol.h"
#include "solver.h"

#include <iostream>
#include <utility>
#include <vector>

int main()
{
    Polygon polygon1;
    Polygon polygon2;
    if (!ReadPolygons(std::cin, polygon1, polygon2)) {
        return 1;
    }

    Solver solver(std::move(polygon1), std::move(polygon2));
    solver.PreProcess();
    SendOk(std::cout);

    std::vector<Vector2D> test_cases;
    if (!ReadTestCases(std::cin, test_cases)) {
        return 1;
    }

    WriteAnswers(std::cout, solver, test_cases);
    return 0;
}
