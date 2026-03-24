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
    // 因为 axis 是单位向量，所以直接点积就是投影长度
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
    // 把初始 polygon2_ 复制一份，再按 vec 平移
    Polygon moved_polygon = polygon2_;
    moved_polygon.MoveByVec(vec);

    // 进行轴分离之前的准备
    double min_overlap = std::numeric_limits<double>::infinity();
    Vector2D smallest_axis;
    const Polygon* polygons[2] = {&polygon1_, &moved_polygon};

    // 对两个多边形
    for (const Polygon* current_polygon : polygons) {
        // 对每个顶点
        for (size_t i = 0; i < current_polygon->vertices.size(); ++i) {
            // 计算边界轴（边的垂线）并归一化
            const Vector2D& p1 = current_polygon->vertices[i];
            const Vector2D& p2 = current_polygon->vertices[(i + 1) % current_polygon->vertices.size()];
            Vector2D axis = (p2 - p1).Perp().Normalize();

            // 计算两个多边形在该轴上的投影
            const Projection proj_a = ProjectPolygon(polygon1_, axis);
            const Projection proj_b = ProjectPolygon(moved_polygon, axis);

            // 两多边形未重叠，返回零向量
            if (proj_a.max <= proj_b.min || proj_b.max <= proj_a.min) {
                return {0.0, 0.0};
            }

            // 计算两个线段的重叠量，并更新最小重叠量和对应的轴
            // 可行位移一
            const double overlap_positive = proj_a.max - proj_b.min;
            // 可行位移二
            const double overlap_negative = proj_b.max - proj_a.min;
            double overlap;
            if (overlap_positive < overlap_negative) {
                overlap = overlap_positive;
            } else {
                overlap = overlap_negative;
                axis = axis * -1.0; // 方向相反
            }

            if (overlap < min_overlap) {
                min_overlap = overlap;
                smallest_axis = axis;
            }
        }
    }

    return smallest_axis * min_overlap;
}
