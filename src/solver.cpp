#include "solver.h"

#include <utility>
#include <vector>

namespace {

constexpr double kConvexityEpsilon = 1e-12;

} // namespace

Solver::Solver(Polygon polygon1, Polygon polygon2)
    : polygon1_(std::move(polygon1)), polygon2_(std::move(polygon2))
{
    UpdateRouteContext();
}

void Solver::PreProcess()
{
    UpdateRouteContext();

    switch (route_context_.route_type) {
    case RouteType::kConvexConvex:
        if (convex_convex_solver_) {
            convex_convex_solver_->PreProcess();
        }
        break;
    case RouteType::kConvexNonConvex:
        if (convex_non_convex_solver_) {
            convex_non_convex_solver_->PreProcess();
        }
        break;
    case RouteType::kNonConvexNonConvex:
        break;
    }
}

Vector2D Solver::Solve(const Vector2D& vec) const
{
    switch (route_context_.route_type) {
    case RouteType::kConvexConvex:
        if (convex_convex_solver_) {
            return convex_convex_solver_->Solve(vec);
        }
        return {0.0, 0.0};
    case RouteType::kConvexNonConvex:
        if (convex_non_convex_solver_) {
            return convex_non_convex_solver_->Solve(vec);
        }
        return {0.0, 0.0};
    case RouteType::kNonConvexNonConvex:
        return {0.0, 0.0};
    }

    return {0.0, 0.0};
}

bool Solver::IsConvexPolygon(const Polygon& polygon)
{
    const std::vector<Vector2D>& vertices = polygon.vertices;
    if (vertices.size() < 3) {
        return false;
    }

    int orientation = 0;
    for (size_t i = 0; i < vertices.size(); ++i) {
        const Vector2D edge1 = vertices[(i + 1) % vertices.size()] - vertices[i];
        const Vector2D edge2 = vertices[(i + 2) % vertices.size()] - vertices[(i + 1) % vertices.size()];
        const double cross = edge1.Cross(edge2);

        if (cross > kConvexityEpsilon) {
            if (orientation < 0) {
                return false;
            }
            orientation = 1;
        } else if (cross < -kConvexityEpsilon) {
            if (orientation > 0) {
                return false;
            }
            orientation = -1;
        }
    }

    return orientation != 0;
}

Solver::RouteType Solver::SelectRoute(bool polygon1_is_convex, bool polygon2_is_convex)
{
    if (polygon1_is_convex && polygon2_is_convex) {
        return RouteType::kConvexConvex;
    }
    if (polygon1_is_convex || polygon2_is_convex) {
        return RouteType::kConvexNonConvex;
    }
    return RouteType::kNonConvexNonConvex;
}

void Solver::UpdateRouteContext()
{
    route_context_.polygon1_is_convex = IsConvexPolygon(polygon1_);
    route_context_.polygon2_is_convex = IsConvexPolygon(polygon2_);
    route_context_.route_type =
        SelectRoute(route_context_.polygon1_is_convex, route_context_.polygon2_is_convex);
    if (route_context_.route_type == RouteType::kConvexConvex) {
        if (!convex_convex_solver_) {
            convex_convex_solver_.reset(new ConvexConvexSolver(polygon1_, polygon2_));
        }
        convex_non_convex_solver_.reset(nullptr);
        return;
    }

    if (route_context_.route_type == RouteType::kConvexNonConvex) {
        convex_convex_solver_.reset(nullptr);
        if (!convex_non_convex_solver_) {
            convex_non_convex_solver_.reset(new ConvexNonConvexSolver(
                polygon1_,
                polygon2_,
                route_context_.polygon1_is_convex,
                route_context_.polygon2_is_convex));
        }
        return;
    }

    convex_convex_solver_.reset(nullptr);
    convex_non_convex_solver_.reset(nullptr);
}
