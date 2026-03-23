#include "protocol.h"

#include <iomanip>
#include <iostream>
#include <string>

bool ReadPolygons(std::istream& input, Polygon& polygon1, Polygon& polygon2)
{
    int polygon1_vertex_count = 0;
    int polygon2_vertex_count = 0;
    input >> polygon1_vertex_count >> polygon2_vertex_count;

    if (polygon1_vertex_count <= 0 || polygon2_vertex_count <= 0) {
        std::cerr << "Input data error: the number of vertices of both polygons should be greater than 2"
                  << std::endl;
        return false;
    }

    polygon1.vertices.resize(polygon1_vertex_count);
    for (int i = 0; i < polygon1_vertex_count; ++i) {
        input >> polygon1.vertices[i].x >> polygon1.vertices[i].y;
    }

    polygon2.vertices.resize(polygon2_vertex_count);
    for (int i = 0; i < polygon2_vertex_count; ++i) {
        input >> polygon2.vertices[i].x >> polygon2.vertices[i].y;
    }

    std::string ok_response;
    input >> ok_response;
    if (ok_response != "OK") {
        std::cerr << "Input data error: waiting for OK after obtaining polygons but I get " << ok_response
                  << std::endl;
        return false;
    }

    return true;
}

bool ReadTestCases(std::istream& input, std::vector<Vector2D>& test_cases)
{
    int test_case_count = 0;
    input >> test_case_count;
    test_cases.resize(test_case_count);

    for (int i = 0; i < test_case_count; ++i) {
        input >> test_cases[i].x >> test_cases[i].y;
    }

    std::string ok_response;
    input >> ok_response;
    if (ok_response != "OK") {
        std::cerr << "Input data error: waiting for OK after that I have received all test points but I get "
                  << ok_response << std::endl;
        return false;
    }

    return true;
}

void SendOk(std::ostream& output)
{
    output << "OK" << std::endl;
    output.flush();
}

void WriteAnswers(std::ostream& output, const Solver& solver, const std::vector<Vector2D>& test_cases)
{
    output << std::fixed << std::setprecision(5);

    for (const auto& test_case : test_cases) {
        const Vector2D result = solver.Solve(test_case);
        output << result.x << " " << result.y << std::endl;
        output.flush();
    }

    SendOk(output);
}
