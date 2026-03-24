#include "solver.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace {

// 匿名命名空间中的函数和常量只在当前 solver.cpp 内部可见，
// 用来承载构造 NFP/配置空间时需要的几何辅助逻辑。

// 浮点误差容忍值，用于判断叉积是否足够接近 0。
constexpr double kEpsilon = 1e-12;

// 将顶点序列旋转到“最低且最靠左”的点作为起点。
// 闵可夫斯基和的线性合并算法要求两个凸多边形都满足这个起点约定。
void RotateToLowestVertex(std::vector<Vector2D>& vertices)
{
    if (vertices.empty()) {
        return;
    }

    size_t start = 0;
    for (size_t i = 1; i < vertices.size(); ++i) {
        if (vertices[i].y < vertices[start].y
            || (vertices[i].y == vertices[start].y && vertices[i].x < vertices[start].x)) {
            start = i;
        }
    }
    std::rotate(vertices.begin(), vertices.begin() + start, vertices.end());
}

// 把顶点序列转换成边向量序列，便于后续按边方向合并两个凸多边形。
std::vector<Vector2D> BuildEdgeVectors(const std::vector<Vector2D>& vertices)
{
    std::vector<Vector2D> edges;
    edges.reserve(vertices.size());

    for (size_t i = 0; i < vertices.size(); ++i) {
        edges.push_back(vertices[(i + 1) % vertices.size()] - vertices[i]);
    }
    return edges;
}

// 计算 -B：把多边形上每个点关于原点取反。
// 配置空间 A ⊕ (-B) 本质上就是 NFP 的一种表示。
Polygon ReflectPolygon(const Polygon& polygon)
{
    Polygon reflected;
    reflected.vertices.reserve(polygon.vertices.size());
    for (const auto& vertex : polygon.vertices) {
        reflected.vertices.push_back(vertex * -1.0);
    }
    return reflected;
}

// 用凸多边形的线性闵可夫斯基和算法构造配置空间 A ⊕ (-B)。
// 对于本题的凸多边形，配置空间内部表示“发生重叠”，边界表示“恰好接触”。
Polygon BuildNFP(const Polygon& polygon1, const Polygon& polygon2)
{
    std::vector<Vector2D> vertices_a = polygon1.vertices;
    std::vector<Vector2D> vertices_b = ReflectPolygon(polygon2).vertices;
    RotateToLowestVertex(vertices_a);
    RotateToLowestVertex(vertices_b);

    const std::vector<Vector2D> edges_a = BuildEdgeVectors(vertices_a);
    const std::vector<Vector2D> edges_b = BuildEdgeVectors(vertices_b);

    // 对凸多边形做闵可夫斯基和，得到配置空间 A ⊕ (-B)。
    std::vector<Vector2D> result;
    result.reserve(vertices_a.size() + vertices_b.size() + 1);

    Vector2D current = vertices_a[0] + vertices_b[0];
    result.push_back(current);

    size_t i = 0;
    size_t j = 0;
    while (i < edges_a.size() || j < edges_b.size()) {
        Vector2D step;
        if (i == edges_a.size()) {
            step = edges_b[j];
            ++j;
        } else if (j == edges_b.size()) {
            step = edges_a[i];
            ++i;
        } else {
            const double turn = edges_a[i].Cross(edges_b[j]);
            if (turn > kEpsilon) {
                step = edges_a[i];
                ++i;
            } else if (turn < -kEpsilon) {
                step = edges_b[j];
                ++j;
            } else {
                step = edges_a[i] + edges_b[j];
                ++i;
                ++j;
            }
        }

        current = current + step;
        result.push_back(current);
    }

    // 题目保证输入顶点逆时针、无重复点、无三点共线，
    // 对凸多边形线性闵可夫斯基和而言，这里最后一个点就是回到起点的闭环点，直接弹掉即可。
    if (result.size() > 1) {
        result.pop_back();
    }

    Polygon configuration_space;
    configuration_space.vertices = std::move(result);
    return configuration_space;
}

// 求点到线段的最近点。
// 在 Solve() 中，我们会把 query 点投影到配置空间边界，得到最近的接触位置。
Vector2D ClosestPointOnSegment(const Vector2D& point, const Vector2D& seg_start, const Vector2D& seg_end)
{
    const Vector2D segment = seg_end - seg_start;
    const double segment_length_sq = segment.LengthSquared();
    if (segment_length_sq <= kEpsilon) {
        return seg_start;
    }

    double projection = (point - seg_start).Dot(segment) / segment_length_sq;
    projection = std::max(0.0, std::min(1.0, projection));
    return seg_start + segment * projection;
}

} // namespace

Solver::Solver(Polygon polygon1, Polygon polygon2)
    : polygon1_(std::move(polygon1)), polygon2_(std::move(polygon2))
{
}

void Solver::PreProcess()
{
    // 预处理阶段直接构造 NFP，后续每个 query 只需做点到边界的最近距离查询。
    NFP_ = BuildNFP(polygon1_, polygon2_);
}

Vector2D Solver::Solve(const Vector2D& vec) const
{
    if (NFP_.vertices.size() < 3) {
        return {0.0, 0.0};
    }

    bool strictly_inside = true;
    double best_distance_sq = std::numeric_limits<double>::infinity();
    Vector2D best_contact_point;

    const std::vector<Vector2D>& vertices = NFP_.vertices;
    for (size_t i = 0; i < vertices.size(); ++i) {
        const Vector2D& edge_start = vertices[i];
        const Vector2D& edge_end = vertices[(i + 1) % vertices.size()];
        const Vector2D edge = edge_end - edge_start;

        // 对 CCW 凸 NFP，点在所有边左侧才表示“严格重叠”；落在边上或外部都应返回零向量。
        if (edge.Cross(vec - edge_start) <= kEpsilon) {
            strictly_inside = false;
        }

        const Vector2D candidate = ClosestPointOnSegment(vec, edge_start, edge_end);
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
