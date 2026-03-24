#include "convex_minkowski.h"

#include "geometry_constants.h"

#include <algorithm>
#include <vector>

namespace convex_minkowski_internal {

void RotateToLowestVertex(std::vector<Vector2D>& vertices)
{
    if (vertices.empty()) {
        return;
    }

    size_t start = 0;
    for (size_t i = 1; i < vertices.size(); ++i) {
        if (vertices[i].y < vertices[start].y
            || (vertices[i].y == vertices[start].y && vertices[i].x < vertices[start].x)) {
            start = i;
        }
    }

    std::rotate(vertices.begin(), vertices.begin() + static_cast<std::ptrdiff_t>(start), vertices.end());
}

std::vector<Vector2D> BuildEdgeVectors(const std::vector<Vector2D>& vertices)
{
    std::vector<Vector2D> edges;
    edges.reserve(vertices.size());

    for (size_t i = 0; i < vertices.size(); ++i) {
        edges.push_back(vertices[(i + 1) % vertices.size()] - vertices[i]);
    }

    return edges;
}

} // namespace convex_minkowski_internal

Polygon ReflectPolygonAboutOrigin(const Polygon& polygon)
{
    Polygon reflected;
    reflected.vertices.reserve(polygon.vertices.size());
    for (size_t i = 0; i < polygon.vertices.size(); ++i) {
        reflected.vertices.push_back(polygon.vertices[i] * -1.0);
    }
    return reflected;
}

Polygon BuildConvexMinkowskiSum(const Polygon& polygon1, const Polygon& polygon2)
{
    std::vector<Vector2D> vertices_a = polygon1.vertices;
    std::vector<Vector2D> vertices_b = polygon2.vertices;
    convex_minkowski_internal::RotateToLowestVertex(vertices_a);
    convex_minkowski_internal::RotateToLowestVertex(vertices_b);

    const std::vector<Vector2D> edges_a = convex_minkowski_internal::BuildEdgeVectors(vertices_a);
    const std::vector<Vector2D> edges_b = convex_minkowski_internal::BuildEdgeVectors(vertices_b);

    std::vector<Vector2D> result;
    result.reserve(vertices_a.size() + vertices_b.size() + 1);

    Vector2D current = vertices_a[0] + vertices_b[0];
    result.push_back(current);

    size_t i = 0;
    size_t j = 0;
    while (i < edges_a.size() || j < edges_b.size()) {
        Vector2D step;
        if (i == edges_a.size()) {
            step = edges_b[j];
            ++j;
        } else if (j == edges_b.size()) {
            step = edges_a[i];
            ++i;
        } else {
            const double turn = edges_a[i].Cross(edges_b[j]);
            if (turn > geometry_constants::kGeomEpsilon) {
                step = edges_a[i];
                ++i;
            } else if (turn < -geometry_constants::kGeomEpsilon) {
                step = edges_b[j];
                ++j;
            } else {
                step = edges_a[i] + edges_b[j];
                ++i;
                ++j;
            }
        }

        current = current + step;
        result.push_back(current);
    }

    if (result.size() > 1) {
        const Vector2D delta = result.back() - result.front();
        if (delta.LengthSquared() <= geometry_constants::kGeomEpsilon * geometry_constants::kGeomEpsilon) {
            result.pop_back();
        }
    }

    Polygon sum_polygon;
    sum_polygon.vertices = result;
    return sum_polygon;
}

Polygon BuildConvexNFP(const Polygon& fixed_polygon, const Polygon& moving_polygon)
{
    return BuildConvexMinkowskiSum(fixed_polygon, ReflectPolygonAboutOrigin(moving_polygon));
}
