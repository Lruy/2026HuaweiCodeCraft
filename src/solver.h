#pragma once

#include "convex_non_convex_solver.h"
#include "convex_convex_solver.h"
#include "geometry.h"

#include <memory>

class Solver {
public:
    Solver(Polygon polygon1, Polygon polygon2);

    void PreProcess();
    Vector2D Solve(const Vector2D& vec) const;

private:
    enum class RouteType {
        kConvexConvex,
        kConvexNonConvex,
        kNonConvexNonConvex,
    };

    struct RouteContext {
        bool polygon1_is_convex = false;
        bool polygon2_is_convex = false;
        RouteType route_type = RouteType::kNonConvexNonConvex;
    };

    static bool IsConvexPolygon(const Polygon& polygon);
    static RouteType SelectRoute(bool polygon1_is_convex, bool polygon2_is_convex);

    void UpdateRouteContext();

    Polygon polygon1_;
    Polygon polygon2_;
    RouteContext route_context_;
    std::unique_ptr<ConvexConvexSolver> convex_convex_solver_;
    std::unique_ptr<ConvexNonConvexSolver> convex_non_convex_solver_;
};
