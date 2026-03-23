#include "solver.h"

#include <algorithm>
#include <limits>
#include <utility>

Solver::Solver(Polygon polygon1, Polygon polygon2)
    : polygon1_(std::move(polygon1)), polygon2_(std::move(polygon2))
{
}

void Solver::PreProcess()
{
    // player can perform preprocessing here
}

Solver::Projection Solver::ProjectPolygon(const Polygon& poly, const Vector2D& axis) const
{
    const double first_projection = poly.vertices[0].Dot(axis);
    double min_projection = first_projection;
    double max_projection = first_projection;

    for (size_t i = 1; i < poly.vertices.size(); ++i) {
        const double projection = poly.vertices[i].Dot(axis);
        if (projection < min_projection) {
            min_projection = projection;
        }
        if (projection > max_projection) {
            max_projection = projection;
        }
    }

    return {min_projection, max_projection};
}

Vector2D Solver::Solve(const Vector2D& vec) const
{
    Polygon moved_polygon = polygon2_;
    moved_polygon.MoveByVec(vec);

    double min_overlap = std::numeric_limits<double>::infinity();
    Vector2D smallest_axis;
    const Polygon* polygons[2] = {&polygon1_, &moved_polygon};

    for (const Polygon* current_polygon : polygons) {
        for (size_t i = 0; i < current_polygon->vertices.size(); ++i) {
            const Vector2D& p1 = current_polygon->vertices[i];
            const Vector2D& p2 = current_polygon->vertices[(i + 1) % current_polygon->vertices.size()];
            const Vector2D axis = (p2 - p1).Perp().Normalize();

            const Projection proj_a = ProjectPolygon(polygon1_, axis);
            const Projection proj_b = ProjectPolygon(moved_polygon, axis);

            if (proj_a.max <= proj_b.min || proj_b.max <= proj_a.min) {
                return {0.0, 0.0};
            }

            const double overlap = std::min(proj_a.max, proj_b.max) - std::max(proj_a.min, proj_b.min);
            if (overlap < min_overlap) {
                min_overlap = overlap;
                smallest_axis = axis;
            }
        }
    }

    const Vector2D direction = moved_polygon.GetCenter() - polygon1_.GetCenter();
    if (smallest_axis.Dot(direction) < 0.0) {
        smallest_axis = smallest_axis * -1.0;
    }

    return smallest_axis * min_overlap;
}
