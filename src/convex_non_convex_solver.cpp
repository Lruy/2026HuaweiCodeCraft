#include "convex_non_convex_solver.h"

#include "convex_minkowski.h"
#include "geometry_constants.h"
#include "polygon_decomposition.h"
#include "polygon_union.h"

#include <algorithm>
#include <vector>

namespace convex_non_convex_solver_internal {

double SignedArea(const std::vector<Vector2D>& vertices)
{
    double area = 0.0;
    for (size_t i = 0; i < vertices.size(); ++i) {
        area += vertices[i].Cross(vertices[(i + 1) % vertices.size()]);
    }
    return area * 0.5;
}

void AppendRingSegments(const Ring& ring, std::vector<BoundarySegment>* segments)
{
    if (ring.vertices.size() < 2) {
        return;
    }

    for (size_t i = 0; i < ring.vertices.size(); ++i) {
        const Vector2D& start = ring.vertices[i];
        const Vector2D& end = ring.vertices[(i + 1) % ring.vertices.size()];
        if ((end - start).LengthSquared()
            <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon) {
            continue;
        }
        segments->push_back(BoundarySegment(start, end));
    }
}

} // namespace convex_non_convex_solver_internal

ConvexNonConvexSolver::ConvexNonConvexSolver(
    Polygon polygon1,
    Polygon polygon2,
    bool polygon1_is_convex,
    bool polygon2_is_convex)
    : polygon1_(std::move(polygon1))
    , polygon2_(std::move(polygon2))
    , polygon1_is_convex_(polygon1_is_convex)
    , polygon2_is_convex_(polygon2_is_convex)
    , preprocess_successful_(false)
{
}

void ConvexNonConvexSolver::PreProcess()
{
    preprocess_successful_ = false;
    nfp_union_ = ComplexPolygon();
    nfp_pieces_.clear();
    boundary_bvh_.Build(std::vector<BoundarySegment>());

    const Polygon reflected_polygon2 = ReflectPolygonAboutOrigin(polygon2_);

    const Polygon* convex_polygon = nullptr;
    const Polygon* non_convex_polygon = nullptr;
    if (polygon1_is_convex_ && !polygon2_is_convex_) {
        convex_polygon = &polygon1_;
        non_convex_polygon = &reflected_polygon2;
    } else if (!polygon1_is_convex_ && polygon2_is_convex_) {
        convex_polygon = &reflected_polygon2;
        non_convex_polygon = &polygon1_;
    } else {
        return;
    }

    const std::vector<Polygon> convex_parts = TriangulateEarClipping(*non_convex_polygon);
    if (convex_parts.empty()) {
        return;
    }

    std::vector<Polygon> nfp_pieces;
    nfp_pieces.reserve(convex_parts.size());
    for (size_t i = 0; i < convex_parts.size(); ++i) {
        Polygon piece = BuildConvexMinkowskiSum(*convex_polygon, convex_parts[i]);
        if (piece.vertices.size() < 3) {
            continue;
        }
        if (std::abs(convex_non_convex_solver_internal::SignedArea(piece.vertices))
            <= geometry_constants::kAreaEpsilon) {
            continue;
        }
        nfp_pieces.push_back(piece);
    }

    if (nfp_pieces.empty()) {
        return;
    }

    nfp_pieces_ = nfp_pieces;
    nfp_union_ = UnionAllConvexPolygons(nfp_pieces);
    const std::vector<BoundarySegment> boundary_segments = BuildUnionBoundarySegments(nfp_pieces_);

    if (boundary_segments.empty()) {
        return;
    }

    boundary_bvh_.Build(boundary_segments);
    preprocess_successful_ = true;
}

Vector2D ConvexNonConvexSolver::Solve(const Vector2D& vec) const
{
    if (!preprocess_successful_) {
        return Vector2D();
    }

    const double boundary_distance = boundary_bvh_.QueryDistanceToBoundary(vec);
    if (boundary_distance <= geometry_constants::kBoundaryEpsilon) {
        return Vector2D();
    }

    if (!ConvexPolygonsUnionContainsStrict(nfp_pieces_, vec)) {
        return Vector2D();
    }

    const NearestPointResult nearest = boundary_bvh_.QueryNearestPoint(vec);
    if (!nearest.found) {
        return Vector2D();
    }

    return nearest.point - vec;
}
