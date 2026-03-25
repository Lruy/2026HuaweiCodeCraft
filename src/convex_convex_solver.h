#pragma once

#include "geometry.h"

#include <cstddef>

class ConvexConvexSolver {
public:
    ConvexConvexSolver(Polygon polygon1, Polygon polygon2);

    void PreProcess();
    Vector2D Solve(const Vector2D& vec) const;

private:
    struct EdgeRecord {
        Vector2D start;
        Vector2D end;
        Vector2D direction;
        long double direction_length_sq;
    };

    void ResetPreprocessData();
    bool IsStrictlyInsideNFP(const Vector2D& vec) const;
    std::size_t ComputeCellIndex(const Vector2D& vec) const;
    Vector2D QueryNearestBoundaryPoint(const Vector2D& vec) const;

    Polygon polygon1_;
    Polygon polygon2_;
    Polygon nfp_;
    bool preprocess_successful_;
    std::vector<EdgeRecord> edges_;
    double min_x_;
    double max_x_;
    double min_y_;
    double max_y_;
    double bbox_diag_;
    int grid_x_;
    int grid_y_;
    double cell_w_;
    double cell_h_;
    std::vector<std::size_t> cell_offsets_;
    std::vector<int> cell_edge_indices_;
};
