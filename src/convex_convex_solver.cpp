#include "convex_convex_solver.h"

#include "convex_minkowski.h"
#include "geometry_constants.h"

#include <limits>
#include <vector>

namespace convex_convex_solver_internal {

Vector2D ClosestPointOnSegment(const Vector2D& point, const Vector2D& seg_start, const Vector2D& seg_end)
{
    const Vector2D segment = seg_end - seg_start;
    const double segment_length_sq = segment.LengthSquared();
    if (segment_length_sq
        <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon) {
        return seg_start;
    }

    double projection = (point - seg_start).Dot(segment) / segment_length_sq;
    projection = std::max(0.0, std::min(1.0, projection));
    return seg_start + segment * projection;
}

} // namespace convex_convex_solver_internal

ConvexConvexSolver::ConvexConvexSolver(Polygon polygon1, Polygon polygon2)
    : polygon1_(std::move(polygon1)), polygon2_(std::move(polygon2))
{
}

void ConvexConvexSolver::PreProcess()
{
    nfp_ = BuildConvexNFP(polygon1_, polygon2_);
}

Vector2D ConvexConvexSolver::Solve(const Vector2D& vec) const
{
    if (nfp_.vertices.size() < 3) {
        return {0.0, 0.0};
    }

    bool strictly_inside = true;
    double best_distance_sq = std::numeric_limits<double>::infinity();
    Vector2D best_contact_point;

    const std::vector<Vector2D>& vertices = nfp_.vertices;
    for (size_t i = 0; i < vertices.size(); ++i) {
        const Vector2D& edge_start = vertices[i];
        const Vector2D& edge_end = vertices[(i + 1) % vertices.size()];
        const Vector2D edge = edge_end - edge_start;

        if (edge.Cross(vec - edge_start) <= geometry_constants::kGeomEpsilon) {
            strictly_inside = false;
        }

        const Vector2D candidate =
            convex_convex_solver_internal::ClosestPointOnSegment(vec, edge_start, edge_end);
        const double distance_sq = (candidate - vec).LengthSquared();
        if (distance_sq < best_distance_sq) {
            best_distance_sq = distance_sq;
            best_contact_point = candidate;
        }
    }

    if (!strictly_inside) {
        return {0.0, 0.0};
    }

    return best_contact_point - vec;
}
