#include "segment_bvh.h"

#include "geometry_constants.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace segment_bvh_internal {

AABB MakeSegmentAABB(const Vector2D& start, const Vector2D& end)
{
    return {std::min(start.x, end.x), std::min(start.y, end.y), std::max(start.x, end.x), std::max(start.y, end.y)};
}

AABB MergeAABBs(const AABB& lhs, const AABB& rhs)
{
    return {std::min(lhs.min_x, rhs.min_x),
            std::min(lhs.min_y, rhs.min_y),
            std::max(lhs.max_x, rhs.max_x),
            std::max(lhs.max_y, rhs.max_y)};
}

double DistanceSquaredToAABB(const Vector2D& point, const AABB& box)
{
    double dx = 0.0;
    if (point.x < box.min_x) {
        dx = box.min_x - point.x;
    } else if (point.x > box.max_x) {
        dx = point.x - box.max_x;
    }

    double dy = 0.0;
    if (point.y < box.min_y) {
        dy = box.min_y - point.y;
    } else if (point.y > box.max_y) {
        dy = point.y - box.max_y;
    }

    return dx * dx + dy * dy;
}

Vector2D ClosestPointOnSegment(const Vector2D& point, const BoundarySegment& segment)
{
    const Vector2D direction = segment.end - segment.start;
    const double length_sq = direction.LengthSquared();
    if (length_sq <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon) {
        return segment.start;
    }

    double projection = (point - segment.start).Dot(direction) / length_sq;
    if (projection < 0.0) {
        projection = 0.0;
    } else if (projection > 1.0) {
        projection = 1.0;
    }
    return segment.start + direction * projection;
}

double SegmentCenterAlongAxis(const BoundarySegment& segment, int axis)
{
    if (axis == 0) {
        return (segment.start.x + segment.end.x) * 0.5;
    }
    return (segment.start.y + segment.end.y) * 0.5;
}

} // namespace segment_bvh_internal

BoundarySegment::BoundarySegment(const Vector2D& start_value, const Vector2D& end_value)
    : start(start_value), end(end_value), box(segment_bvh_internal::MakeSegmentAABB(start_value, end_value))
{
}

void SegmentBVH::Build(const std::vector<BoundarySegment>& segments)
{
    segments_ = segments;
    nodes_.clear();
    if (segments_.empty()) {
        root_index_ = -1;
        return;
    }

    root_index_ = BuildNode(0, static_cast<int>(segments_.size()));
}

NearestPointResult SegmentBVH::QueryNearestPoint(const Vector2D& point) const
{
    NearestPointResult result;
    result.point = Vector2D();
    result.distance_sq = std::numeric_limits<double>::infinity();
    result.found = false;

    if (segments_.empty()) {
        return result;
    }

    for (size_t i = 0; i < segments_.size(); ++i) {
        const Vector2D candidate = segment_bvh_internal::ClosestPointOnSegment(point, segments_[i]);
        const double distance_sq = (candidate - point).LengthSquared();
        if (distance_sq < result.distance_sq) {
            result.point = candidate;
            result.distance_sq = distance_sq;
            result.found = true;
        }
    }
    return result;
}

double SegmentBVH::QueryDistanceToBoundary(const Vector2D& point) const
{
    const NearestPointResult result = QueryNearestPoint(point);
    if (!result.found) {
        return std::numeric_limits<double>::infinity();
    }
    return std::sqrt(result.distance_sq);
}

int SegmentBVH::BuildNode(int begin, int end)
{
    Node node;
    node.begin = begin;
    node.end = end;
    node.left = -1;
    node.right = -1;
    node.is_leaf = false;

    node.box = segments_[begin].box;
    for (int i = begin + 1; i < end; ++i) {
        node.box = segment_bvh_internal::MergeAABBs(node.box, segments_[i].box);
    }

    const int node_index = static_cast<int>(nodes_.size());
    nodes_.push_back(node);

    if (end - begin <= 8) {
        nodes_[node_index].is_leaf = true;
        return node_index;
    }

    const double span_x = nodes_[node_index].box.max_x - nodes_[node_index].box.min_x;
    const double span_y = nodes_[node_index].box.max_y - nodes_[node_index].box.min_y;
    const int axis = span_x >= span_y ? 0 : 1;
    const int mid = begin + (end - begin) / 2;

    std::nth_element(
        segments_.begin() + begin,
        segments_.begin() + mid,
        segments_.begin() + end,
        [axis](const BoundarySegment& lhs, const BoundarySegment& rhs) {
            return segment_bvh_internal::SegmentCenterAlongAxis(lhs, axis)
                < segment_bvh_internal::SegmentCenterAlongAxis(rhs, axis);
        });

    nodes_[node_index].left = BuildNode(begin, mid);
    nodes_[node_index].right = BuildNode(mid, end);
    return node_index;
}

void SegmentBVH::QueryNode(int node_index, const Vector2D& point, NearestPointResult* best_result) const
{
    const Node& node = nodes_[node_index];
    if (segment_bvh_internal::DistanceSquaredToAABB(point, node.box) >= best_result->distance_sq) {
        return;
    }

    if (node.is_leaf) {
        for (int i = node.begin; i < node.end; ++i) {
            const Vector2D candidate = segment_bvh_internal::ClosestPointOnSegment(point, segments_[i]);
            const double distance_sq = (candidate - point).LengthSquared();
            if (distance_sq < best_result->distance_sq) {
                best_result->point = candidate;
                best_result->distance_sq = distance_sq;
                best_result->found = true;
            }
        }
        return;
    }

    const double left_distance = segment_bvh_internal::DistanceSquaredToAABB(point, nodes_[node.left].box);
    const double right_distance = segment_bvh_internal::DistanceSquaredToAABB(point, nodes_[node.right].box);
    if (left_distance < right_distance) {
        QueryNode(node.left, point, best_result);
        QueryNode(node.right, point, best_result);
    } else {
        QueryNode(node.right, point, best_result);
        QueryNode(node.left, point, best_result);
    }
}
