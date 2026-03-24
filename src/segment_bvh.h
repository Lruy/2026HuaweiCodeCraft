#pragma once

#include "geometry.h"

#include <vector>

struct AABB {
    double min_x;
    double min_y;
    double max_x;
    double max_y;
};

struct BoundarySegment {
    Vector2D start;
    Vector2D end;
    AABB box;

    BoundarySegment() : start(), end(), box{0.0, 0.0, 0.0, 0.0} {}

    BoundarySegment(const Vector2D& start_value, const Vector2D& end_value);
};

struct NearestPointResult {
    Vector2D point;
    double distance_sq;
    bool found;
};

class SegmentBVH {
public:
    void Build(const std::vector<BoundarySegment>& segments);
    NearestPointResult QueryNearestPoint(const Vector2D& point) const;
    double QueryDistanceToBoundary(const Vector2D& point) const;

private:
    struct Node {
        AABB box;
        int left;
        int right;
        int begin;
        int end;
        bool is_leaf;
    };

    int BuildNode(int begin, int end);
    void QueryNode(int node_index, const Vector2D& point, NearestPointResult* best_result) const;

    std::vector<BoundarySegment> segments_;
    std::vector<Node> nodes_;
    int root_index_ = -1;
};
