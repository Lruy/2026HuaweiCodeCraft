#include "convex_convex_solver.h"

#include "convex_minkowski.h"
#include "geometry_constants.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace convex_convex_solver_internal {

const double kConvexConvexOutputGuard = 1.5e-5;
const int kMinGridResolution = 16;
const int kMaxGridResolution = 128;
const int kMinTargetCells = 256;
const int kMaxTargetCells = 16384;

template <typename T>
T ClampValue(T value, T lower, T upper)
{
    if (value < lower) {
        return lower;
    }
    if (value > upper) {
        return upper;
    }
    return value;
}

long double DotLongDouble(const Vector2D& lhs, const Vector2D& rhs)
{
    return static_cast<long double>(lhs.x) * static_cast<long double>(rhs.x)
        + static_cast<long double>(lhs.y) * static_cast<long double>(rhs.y);
}

long double CrossLongDouble(const Vector2D& lhs, const Vector2D& rhs)
{
    return static_cast<long double>(lhs.x) * static_cast<long double>(rhs.y)
        - static_cast<long double>(lhs.y) * static_cast<long double>(rhs.x);
}

long double LengthSquaredLongDouble(const Vector2D& vec)
{
    return DotLongDouble(vec, vec);
}

bool PointsEquivalent(const Vector2D& lhs, const Vector2D& rhs)
{
    return LengthSquaredLongDouble(lhs - rhs)
        <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon;
}

long double SignedAreaLongDouble(const std::vector<Vector2D>& vertices)
{
    long double area = 0.0L;
    for (size_t i = 0; i < vertices.size(); ++i) {
        area += CrossLongDouble(vertices[i], vertices[(i + 1) % vertices.size()]);
    }
    return area * 0.5L;
}

void RotateToLowestVertex(std::vector<Vector2D>* vertices)
{
    size_t start = 0;
    for (size_t i = 1; i < vertices->size(); ++i) {
        if ((*vertices)[i].y < (*vertices)[start].y
            || ((*vertices)[i].y == (*vertices)[start].y && (*vertices)[i].x < (*vertices)[start].x)) {
            start = i;
        }
    }

    std::rotate(
        vertices->begin(),
        vertices->begin() + static_cast<std::ptrdiff_t>(start),
        vertices->end());
}

bool NormalizeConvexPolygon(Polygon* polygon)
{
    std::vector<Vector2D> vertices;
    vertices.reserve(polygon->vertices.size());
    for (size_t i = 0; i < polygon->vertices.size(); ++i) {
        if (!vertices.empty() && PointsEquivalent(vertices.back(), polygon->vertices[i])) {
            continue;
        }
        vertices.push_back(polygon->vertices[i]);
    }

    if (vertices.size() > 1 && PointsEquivalent(vertices.front(), vertices.back())) {
        vertices.pop_back();
    }
    if (vertices.size() < 3) {
        return false;
    }

    bool changed = true;
    while (changed && vertices.size() >= 3) {
        changed = false;
        for (size_t i = 0; i < vertices.size(); ++i) {
            const Vector2D& prev = vertices[(i + vertices.size() - 1) % vertices.size()];
            const Vector2D& curr = vertices[i];
            const Vector2D& next = vertices[(i + 1) % vertices.size()];
            const Vector2D prev_edge = curr - prev;
            const Vector2D next_edge = next - curr;

            if (LengthSquaredLongDouble(prev_edge)
                    <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon
                || LengthSquaredLongDouble(next_edge)
                    <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon
                || std::abs(CrossLongDouble(prev_edge, next_edge)) <= geometry_constants::kGeomEpsilon) {
                vertices.erase(vertices.begin() + static_cast<std::ptrdiff_t>(i));
                changed = true;
                break;
            }
        }
    }

    if (vertices.size() < 3) {
        return false;
    }

    const long double signed_area = SignedAreaLongDouble(vertices);
    if (std::abs(signed_area) <= geometry_constants::kAreaEpsilon) {
        return false;
    }
    if (signed_area < 0.0L) {
        std::reverse(vertices.begin(), vertices.end());
    }

    RotateToLowestVertex(&vertices);
    polygon->vertices.swap(vertices);
    return true;
}

void ComputeBoundingBox(
    const std::vector<Vector2D>& vertices,
    double* min_x,
    double* max_x,
    double* min_y,
    double* max_y)
{
    *min_x = vertices[0].x;
    *max_x = vertices[0].x;
    *min_y = vertices[0].y;
    *max_y = vertices[0].y;

    for (size_t i = 1; i < vertices.size(); ++i) {
        *min_x = std::min(*min_x, vertices[i].x);
        *max_x = std::max(*max_x, vertices[i].x);
        *min_y = std::min(*min_y, vertices[i].y);
        *max_y = std::max(*max_y, vertices[i].y);
    }
}

Vector2D ClosestPointOnSegment(
    const Vector2D& point,
    const Vector2D& seg_start,
    const Vector2D& seg_direction,
    long double segment_length_sq)
{
    long double projection =
        DotLongDouble(point - seg_start, seg_direction) / segment_length_sq;
    if (projection < 0.0L) {
        projection = 0.0L;
    } else if (projection > 1.0L) {
        projection = 1.0L;
    }
    return seg_start + seg_direction * static_cast<double>(projection);
}

Vector2D ApplyOutputGuard(const Vector2D& mtv)
{
    const double length = mtv.Length();
    if (length <= geometry_constants::kBoundaryEpsilon) {
        return mtv;
    }

    const double scale = (length + kConvexConvexOutputGuard) / length;
    return mtv * scale;
}

} // namespace convex_convex_solver_internal

ConvexConvexSolver::ConvexConvexSolver(Polygon polygon1, Polygon polygon2)
    : polygon1_(std::move(polygon1))
    , polygon2_(std::move(polygon2))
    , preprocess_successful_(false)
    , min_x_(0.0)
    , max_x_(0.0)
    , min_y_(0.0)
    , max_y_(0.0)
    , bbox_diag_(0.0)
    , grid_x_(0)
    , grid_y_(0)
    , cell_w_(0.0)
    , cell_h_(0.0)
{
}

void ConvexConvexSolver::ResetPreprocessData()
{
    preprocess_successful_ = false;
    nfp_ = Polygon();
    edges_.clear();
    min_x_ = max_x_ = min_y_ = max_y_ = bbox_diag_ = 0.0;
    grid_x_ = grid_y_ = 0;
    cell_w_ = cell_h_ = 0.0;
    cell_offsets_.clear();
    cell_edge_indices_.clear();
}

void ConvexConvexSolver::PreProcess()
{
    ResetPreprocessData();

    Polygon nfp = BuildConvexNFP(polygon1_, polygon2_);
    if (!convex_convex_solver_internal::NormalizeConvexPolygon(&nfp)) {
        return;
    }

    nfp_ = nfp;
    const std::vector<Vector2D>& vertices = nfp_.vertices;
    edges_.reserve(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        const Vector2D& start = vertices[i];
        const Vector2D& end = vertices[(i + 1) % vertices.size()];
        const Vector2D direction = end - start;
        const long double direction_length_sq =
            convex_convex_solver_internal::LengthSquaredLongDouble(direction);
        if (direction_length_sq
            <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon) {
            ResetPreprocessData();
            return;
        }

        EdgeRecord edge;
        edge.start = start;
        edge.end = end;
        edge.direction = direction;
        edge.direction_length_sq = direction_length_sq;
        edges_.push_back(edge);
    }

    convex_convex_solver_internal::ComputeBoundingBox(
        vertices,
        &min_x_,
        &max_x_,
        &min_y_,
        &max_y_);
    const double width = max_x_ - min_x_;
    const double height = max_y_ - min_y_;
    bbox_diag_ = std::sqrt(width * width + height * height);

    const int edge_count = static_cast<int>(edges_.size());
    const int target_cells = convex_convex_solver_internal::ClampValue(
        8 * edge_count,
        convex_convex_solver_internal::kMinTargetCells,
        convex_convex_solver_internal::kMaxTargetCells);
    const double safe_w = std::max(width, geometry_constants::kBoundaryEpsilon);
    const double safe_h = std::max(height, geometry_constants::kBoundaryEpsilon);
    const double aspect = safe_w / safe_h;

    grid_x_ = convex_convex_solver_internal::ClampValue(
        static_cast<int>(std::lround(std::sqrt(static_cast<double>(target_cells) * aspect))),
        convex_convex_solver_internal::kMinGridResolution,
        convex_convex_solver_internal::kMaxGridResolution);
    grid_y_ = convex_convex_solver_internal::ClampValue(
        static_cast<int>(std::lround(std::sqrt(static_cast<double>(target_cells) / aspect))),
        convex_convex_solver_internal::kMinGridResolution,
        convex_convex_solver_internal::kMaxGridResolution);
    cell_w_ = safe_w / static_cast<double>(grid_x_);
    cell_h_ = safe_h / static_cast<double>(grid_y_);

    const std::size_t cell_count = static_cast<std::size_t>(grid_x_) * static_cast<std::size_t>(grid_y_);
    cell_offsets_.assign(cell_count + 1, 0);
    cell_edge_indices_.clear();
    cell_edge_indices_.reserve(cell_count * 4);

    const double cell_radius = 0.5 * std::sqrt(cell_w_ * cell_w_ + cell_h_ * cell_h_);
    const double candidate_eps =
        std::max(geometry_constants::kBoundaryEpsilon, 1e-12 * bbox_diag_);
    std::vector<double> center_distances(edges_.size(), 0.0);

    for (std::size_t cell_id = 0; cell_id < cell_count; ++cell_id) {
        cell_offsets_[cell_id] = cell_edge_indices_.size();

        const int ix = static_cast<int>(cell_id % static_cast<std::size_t>(grid_x_));
        const int iy = static_cast<int>(cell_id / static_cast<std::size_t>(grid_x_));
        const Vector2D center(
            min_x_ + (static_cast<double>(ix) + 0.5) * cell_w_,
            min_y_ + (static_cast<double>(iy) + 0.5) * cell_h_);

        double min_distance = std::numeric_limits<double>::infinity();
        int nearest_edge_index = -1;
        for (size_t i = 0; i < edges_.size(); ++i) {
            const EdgeRecord& edge = edges_[i];
            const Vector2D candidate = convex_convex_solver_internal::ClosestPointOnSegment(
                center,
                edge.start,
                edge.direction,
                edge.direction_length_sq);
            const double distance = std::sqrt(static_cast<double>(
                convex_convex_solver_internal::LengthSquaredLongDouble(candidate - center)));
            center_distances[i] = distance;
            if (distance < min_distance) {
                min_distance = distance;
                nearest_edge_index = static_cast<int>(i);
            }
        }

        if (nearest_edge_index < 0) {
            ResetPreprocessData();
            return;
        }

        cell_edge_indices_.push_back(nearest_edge_index);
        const double threshold = min_distance + 2.0 * cell_radius + candidate_eps;
        for (size_t i = 0; i < center_distances.size(); ++i) {
            if (static_cast<int>(i) == nearest_edge_index) {
                continue;
            }
            if (center_distances[i] <= threshold) {
                cell_edge_indices_.push_back(static_cast<int>(i));
            }
        }
    }
    cell_offsets_[cell_count] = cell_edge_indices_.size();
    preprocess_successful_ = true;
}

bool ConvexConvexSolver::IsStrictlyInsideNFP(const Vector2D& vec) const
{
    const std::vector<Vector2D>& vertices = nfp_.vertices;
    const Vector2D& origin = vertices[0];

    if (convex_convex_solver_internal::CrossLongDouble(vertices[1] - origin, vec - origin)
        <= geometry_constants::kGeomEpsilon) {
        return false;
    }
    if (convex_convex_solver_internal::CrossLongDouble(vertices.back() - origin, vec - origin)
        >= -geometry_constants::kGeomEpsilon) {
        return false;
    }

    size_t lo = 1;
    size_t hi = vertices.size() - 1;
    while (hi - lo > 1) {
        const size_t mid = lo + (hi - lo) / 2;
        if (convex_convex_solver_internal::CrossLongDouble(vertices[mid] - origin, vec - origin)
            > geometry_constants::kGeomEpsilon) {
            lo = mid;
        } else {
            hi = mid;
        }
    }

    return convex_convex_solver_internal::CrossLongDouble(
               vertices[lo + 1] - vertices[lo],
               vec - vertices[lo])
        > geometry_constants::kGeomEpsilon;
}

std::size_t ConvexConvexSolver::ComputeCellIndex(const Vector2D& vec) const
{
    const int ix = convex_convex_solver_internal::ClampValue(
        static_cast<int>(std::floor((vec.x - min_x_) / cell_w_)),
        0,
        grid_x_ - 1);
    const int iy = convex_convex_solver_internal::ClampValue(
        static_cast<int>(std::floor((vec.y - min_y_) / cell_h_)),
        0,
        grid_y_ - 1);
    return static_cast<std::size_t>(iy) * static_cast<std::size_t>(grid_x_) + static_cast<std::size_t>(ix);
}

Vector2D ConvexConvexSolver::QueryNearestBoundaryPoint(const Vector2D& vec) const
{
    const std::size_t cell_index = ComputeCellIndex(vec);
    const std::size_t begin = cell_offsets_[cell_index];
    const std::size_t end = cell_offsets_[cell_index + 1];
    assert(begin < end);
    if (begin >= end) {
        return vec;
    }

    double best_distance_sq = std::numeric_limits<double>::infinity();
    Vector2D best_contact_point = vec;
    for (std::size_t i = begin; i < end; ++i) {
        const EdgeRecord& edge = edges_[cell_edge_indices_[i]];
        const Vector2D candidate = convex_convex_solver_internal::ClosestPointOnSegment(
            vec,
            edge.start,
            edge.direction,
            edge.direction_length_sq);
        const double distance_sq = static_cast<double>(
            convex_convex_solver_internal::LengthSquaredLongDouble(candidate - vec));
        if (distance_sq < best_distance_sq) {
            best_distance_sq = distance_sq;
            best_contact_point = candidate;
        }
    }

    return best_contact_point;
}

Vector2D ConvexConvexSolver::Solve(const Vector2D& vec) const
{
    if (!preprocess_successful_) {
        return {0.0, 0.0};
    }
    if (vec.x < min_x_ || vec.x > max_x_ || vec.y < min_y_ || vec.y > max_y_) {
        return {0.0, 0.0};
    }
    if (!IsStrictlyInsideNFP(vec)) {
        return {0.0, 0.0};
    }

    const Vector2D best_contact_point = QueryNearestBoundaryPoint(vec);
    return convex_convex_solver_internal::ApplyOutputGuard(best_contact_point - vec);
}
