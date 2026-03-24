#include "polygon_decomposition.h"

#include "geometry_constants.h"

#include <algorithm>
#include <deque>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace polygon_decomposition_internal {

struct VertexNode {
    int original_index;
    int prev;
    int next;
    bool alive;
};

struct IndexedPolygonPiece {
    std::vector<int> indices;
    std::vector<Vector2D> vertices;
};

struct EdgeOccurrence {
    size_t piece_index;
    size_t edge_index;
};

struct QuantizedPointKey {
    long long x;
    long long y;

    bool operator<(const QuantizedPointKey& other) const
    {
        if (x != other.x) {
            return x < other.x;
        }
        return y < other.y;
    }
};

double SignedArea(const std::vector<Vector2D>& vertices)
{
    double area = 0.0;
    for (size_t i = 0; i < vertices.size(); ++i) {
        const Vector2D& current = vertices[i];
        const Vector2D& next = vertices[(i + 1) % vertices.size()];
        area += current.Cross(next);
    }
    return area * 0.5;
}

QuantizedPointKey QuantizePoint(const Vector2D& point)
{
    return {static_cast<long long>(std::llround(point.x / geometry_constants::kTopologyEpsilon)),
            static_cast<long long>(std::llround(point.y / geometry_constants::kTopologyEpsilon))};
}

bool PointsEquivalent(const Vector2D& lhs, const Vector2D& rhs)
{
    return (lhs - rhs).LengthSquared()
        <= geometry_constants::kTopologyEpsilon * geometry_constants::kTopologyEpsilon;
}

void RemoveConsecutiveDuplicates(std::vector<Vector2D>& vertices, std::vector<int>* indices)
{
    if (vertices.empty()) {
        return;
    }

    std::vector<Vector2D> cleaned_vertices;
    std::vector<int> cleaned_indices;
    cleaned_vertices.reserve(vertices.size());
    if (indices != nullptr) {
        cleaned_indices.reserve(indices->size());
    }

    for (size_t i = 0; i < vertices.size(); ++i) {
        if (!cleaned_vertices.empty() && PointsEquivalent(cleaned_vertices.back(), vertices[i])) {
            continue;
        }
        cleaned_vertices.push_back(vertices[i]);
        if (indices != nullptr) {
            cleaned_indices.push_back((*indices)[i]);
        }
    }

    if (cleaned_vertices.size() > 1 && PointsEquivalent(cleaned_vertices.front(), cleaned_vertices.back())) {
        cleaned_vertices.pop_back();
        if (indices != nullptr) {
            cleaned_indices.pop_back();
        }
    }

    vertices.swap(cleaned_vertices);
    if (indices != nullptr) {
        indices->swap(cleaned_indices);
    }
}

void RemoveCollinearVertices(std::vector<Vector2D>& vertices, std::vector<int>* indices)
{
    if (vertices.size() < 3) {
        return;
    }

    bool changed = true;
    while (changed && vertices.size() >= 3) {
        changed = false;
        for (size_t i = 0; i < vertices.size(); ++i) {
            const Vector2D& prev = vertices[(i + vertices.size() - 1) % vertices.size()];
            const Vector2D& curr = vertices[i];
            const Vector2D& next = vertices[(i + 1) % vertices.size()];
            const double cross = (curr - prev).Cross(next - curr);
            if (std::abs(cross) <= geometry_constants::kGeomEpsilon) {
                vertices.erase(vertices.begin() + static_cast<std::ptrdiff_t>(i));
                if (indices != nullptr) {
                    indices->erase(indices->begin() + static_cast<std::ptrdiff_t>(i));
                }
                changed = true;
                break;
            }
        }
    }
}

Polygon EnsureCCWPolygon(const Polygon& polygon)
{
    Polygon normalized = polygon;
    RemoveConsecutiveDuplicates(normalized.vertices, nullptr);
    RemoveCollinearVertices(normalized.vertices, nullptr);
    if (SignedArea(normalized.vertices) < 0.0) {
        std::reverse(normalized.vertices.begin(), normalized.vertices.end());
    }
    return normalized;
}

IndexedPolygonPiece EnsureCCWIndexedPiece(const IndexedPolygonPiece& piece)
{
    IndexedPolygonPiece normalized = piece;
    RemoveConsecutiveDuplicates(normalized.vertices, &normalized.indices);
    RemoveCollinearVertices(normalized.vertices, &normalized.indices);
    if (SignedArea(normalized.vertices) < 0.0) {
        std::reverse(normalized.vertices.begin(), normalized.vertices.end());
        std::reverse(normalized.indices.begin(), normalized.indices.end());
    }
    return normalized;
}

bool PointInTriangleInclusive(
    const Vector2D& point,
    const Vector2D& triangle_a,
    const Vector2D& triangle_b,
    const Vector2D& triangle_c)
{
    const double cross1 = (triangle_b - triangle_a).Cross(point - triangle_a);
    const double cross2 = (triangle_c - triangle_b).Cross(point - triangle_b);
    const double cross3 = (triangle_a - triangle_c).Cross(point - triangle_c);

    return cross1 >= -geometry_constants::kGeomEpsilon
        && cross2 >= -geometry_constants::kGeomEpsilon
        && cross3 >= -geometry_constants::kGeomEpsilon;
}

bool IsConvexVertex(
    int node_index,
    const std::vector<VertexNode>& nodes,
    const std::vector<Vector2D>& vertices)
{
    const VertexNode& node = nodes[node_index];
    const Vector2D& prev = vertices[nodes[node.prev].original_index];
    const Vector2D& curr = vertices[node.original_index];
    const Vector2D& next = vertices[nodes[node.next].original_index];
    return (curr - prev).Cross(next - curr) > geometry_constants::kGeomEpsilon;
}

bool IsEar(
    int node_index,
    const std::vector<VertexNode>& nodes,
    const std::vector<Vector2D>& vertices)
{
    if (!nodes[node_index].alive || !IsConvexVertex(node_index, nodes, vertices)) {
        return false;
    }

    const VertexNode& node = nodes[node_index];
    const Vector2D& triangle_a = vertices[nodes[node.prev].original_index];
    const Vector2D& triangle_b = vertices[node.original_index];
    const Vector2D& triangle_c = vertices[nodes[node.next].original_index];

    for (size_t i = 0; i < nodes.size(); ++i) {
        if (!nodes[i].alive) {
            continue;
        }
        if (static_cast<int>(i) == node.prev || static_cast<int>(i) == node_index || static_cast<int>(i) == node.next) {
            continue;
        }
        if (!IsConvexVertex(static_cast<int>(i), nodes, vertices)) {
            const Vector2D& candidate = vertices[nodes[i].original_index];
            if (PointInTriangleInclusive(candidate, triangle_a, triangle_b, triangle_c)) {
                return false;
            }
        }
    }

    return true;
}

std::vector<IndexedPolygonPiece> TriangulateEarClippingIndexed(const Polygon& polygon)
{
    Polygon normalized = EnsureCCWPolygon(polygon);
    const std::vector<Vector2D>& vertices = normalized.vertices;
    if (vertices.size() < 3) {
        return std::vector<IndexedPolygonPiece>();
    }

    std::vector<VertexNode> nodes(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        nodes[i].original_index = static_cast<int>(i);
        nodes[i].prev = static_cast<int>((i + vertices.size() - 1) % vertices.size());
        nodes[i].next = static_cast<int>((i + 1) % vertices.size());
        nodes[i].alive = true;
    }

    std::deque<int> ear_queue;
    std::vector<bool> queued(vertices.size(), false);
    for (size_t i = 0; i < vertices.size(); ++i) {
        if (IsEar(static_cast<int>(i), nodes, vertices)) {
            ear_queue.push_back(static_cast<int>(i));
            queued[i] = true;
        }
    }

    std::vector<IndexedPolygonPiece> triangles;
    int alive_count = static_cast<int>(vertices.size());
    while (alive_count > 3) {
        int ear = -1;
        while (!ear_queue.empty()) {
            const int candidate = ear_queue.front();
            ear_queue.pop_front();
            queued[candidate] = false;
            if (nodes[candidate].alive && IsEar(candidate, nodes, vertices)) {
                ear = candidate;
                break;
            }
        }

        if (ear < 0) {
            return std::vector<IndexedPolygonPiece>();
        }

        const VertexNode node = nodes[ear];
        IndexedPolygonPiece triangle;
        triangle.indices.push_back(nodes[node.prev].original_index);
        triangle.indices.push_back(node.original_index);
        triangle.indices.push_back(nodes[node.next].original_index);
        triangle.vertices.push_back(vertices[nodes[node.prev].original_index]);
        triangle.vertices.push_back(vertices[node.original_index]);
        triangle.vertices.push_back(vertices[nodes[node.next].original_index]);
        triangles.push_back(triangle);

        nodes[node.prev].next = node.next;
        nodes[node.next].prev = node.prev;
        nodes[ear].alive = false;
        --alive_count;

        const int neighbors[2] = {node.prev, node.next};
        for (int i = 0; i < 2; ++i) {
            const int neighbor = neighbors[i];
            if (nodes[neighbor].alive && !queued[neighbor]) {
                ear_queue.push_back(neighbor);
                queued[neighbor] = true;
            }
        }
    }

    IndexedPolygonPiece final_triangle;
    int start = -1;
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].alive) {
            start = static_cast<int>(i);
            break;
        }
    }

    if (start < 0) {
        return std::vector<IndexedPolygonPiece>();
    }

    int current = start;
    for (int i = 0; i < 3; ++i) {
        final_triangle.indices.push_back(nodes[current].original_index);
        final_triangle.vertices.push_back(vertices[nodes[current].original_index]);
        current = nodes[current].next;
    }
    triangles.push_back(final_triangle);
    return triangles;
}

typedef std::pair<int, int> EdgeKey;

EdgeKey MakeEdgeKey(int a, int b)
{
    if (a < b) {
        return EdgeKey(a, b);
    }
    return EdgeKey(b, a);
}

bool PieceIsStrictlyConvex(const IndexedPolygonPiece& piece)
{
    if (piece.vertices.size() < 3) {
        return false;
    }

    for (size_t i = 0; i < piece.vertices.size(); ++i) {
        const Vector2D& prev = piece.vertices[(i + piece.vertices.size() - 1) % piece.vertices.size()];
        const Vector2D& curr = piece.vertices[i];
        const Vector2D& next = piece.vertices[(i + 1) % piece.vertices.size()];
        if ((curr - prev).Cross(next - curr) <= geometry_constants::kGeomEpsilon) {
            return false;
        }
    }

    return true;
}

bool BuildMergedBoundary(
    const IndexedPolygonPiece& piece1,
    const IndexedPolygonPiece& piece2,
    const EdgeKey& shared_edge,
    IndexedPolygonPiece* merged_piece)
{
    std::map<int, int> next_vertex;
    std::map<int, Vector2D> coordinates;

    const IndexedPolygonPiece pieces[2] = {piece1, piece2};
    for (int piece_index = 0; piece_index < 2; ++piece_index) {
        const IndexedPolygonPiece& piece = pieces[piece_index];
        for (size_t i = 0; i < piece.indices.size(); ++i) {
            const int from = piece.indices[i];
            const int to = piece.indices[(i + 1) % piece.indices.size()];
            if (MakeEdgeKey(from, to) == shared_edge) {
                continue;
            }

            if (next_vertex.count(from) != 0) {
                return false;
            }
            next_vertex[from] = to;
            coordinates[from] = piece.vertices[i];
            coordinates[to] = piece.vertices[(i + 1) % piece.vertices.size()];
        }
    }

    if (next_vertex.empty()) {
        return false;
    }

    merged_piece->indices.clear();
    merged_piece->vertices.clear();

    int start = next_vertex.begin()->first;
    int current = start;
    std::set<int> visited;
    while (visited.count(current) == 0) {
        visited.insert(current);
        merged_piece->indices.push_back(current);
        merged_piece->vertices.push_back(coordinates[current]);

        std::map<int, int>::const_iterator next_it = next_vertex.find(current);
        if (next_it == next_vertex.end()) {
            return false;
        }
        current = next_it->second;
    }

    if (current != start || merged_piece->indices.size() != next_vertex.size()) {
        return false;
    }

    *merged_piece = EnsureCCWIndexedPiece(*merged_piece);
    if (merged_piece->vertices.size() < 3) {
        return false;
    }
    return PieceIsStrictlyConvex(*merged_piece);
}

std::vector<IndexedPolygonPiece> MergeIndexedPieces(std::vector<IndexedPolygonPiece> pieces)
{
    for (;;) {
        std::map<EdgeKey, std::vector<EdgeOccurrence> > edge_map;
        for (size_t piece_index = 0; piece_index < pieces.size(); ++piece_index) {
            const IndexedPolygonPiece& piece = pieces[piece_index];
            for (size_t edge_index = 0; edge_index < piece.indices.size(); ++edge_index) {
                const int from = piece.indices[edge_index];
                const int to = piece.indices[(edge_index + 1) % piece.indices.size()];
                edge_map[MakeEdgeKey(from, to)].push_back(EdgeOccurrence{piece_index, edge_index});
            }
        }

        bool merged_any = false;
        for (std::map<EdgeKey, std::vector<EdgeOccurrence> >::const_iterator it = edge_map.begin();
             it != edge_map.end();
             ++it) {
            if (it->second.size() != 2) {
                continue;
            }

            const size_t first_piece_index = it->second[0].piece_index;
            const size_t second_piece_index = it->second[1].piece_index;
            if (first_piece_index == second_piece_index) {
                continue;
            }

            IndexedPolygonPiece merged_piece;
            if (!BuildMergedBoundary(pieces[first_piece_index], pieces[second_piece_index], it->first, &merged_piece)) {
                continue;
            }

            pieces[first_piece_index] = merged_piece;
            pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(second_piece_index));
            merged_any = true;
            break;
        }

        if (!merged_any) {
            break;
        }
    }

    return pieces;
}

std::vector<IndexedPolygonPiece> ConvertPolygonsToIndexed(const std::vector<Polygon>& polygons)
{
    std::map<QuantizedPointKey, int> point_to_index;
    std::map<int, Vector2D> index_to_point;
    int next_index = 0;

    std::vector<IndexedPolygonPiece> pieces;
    pieces.reserve(polygons.size());
    for (size_t polygon_index = 0; polygon_index < polygons.size(); ++polygon_index) {
        Polygon normalized = EnsureCCWPolygon(polygons[polygon_index]);
        IndexedPolygonPiece piece;
        for (size_t i = 0; i < normalized.vertices.size(); ++i) {
            const QuantizedPointKey key = QuantizePoint(normalized.vertices[i]);
            if (point_to_index.count(key) == 0) {
                point_to_index[key] = next_index;
                index_to_point[next_index] = normalized.vertices[i];
                ++next_index;
            }
            const int index = point_to_index[key];
            piece.indices.push_back(index);
            piece.vertices.push_back(index_to_point[index]);
        }
        pieces.push_back(EnsureCCWIndexedPiece(piece));
    }

    return pieces;
}

std::vector<Polygon> ConvertIndexedToPolygons(const std::vector<IndexedPolygonPiece>& pieces)
{
    std::vector<Polygon> polygons;
    polygons.reserve(pieces.size());
    for (size_t i = 0; i < pieces.size(); ++i) {
        Polygon polygon;
        polygon.vertices = pieces[i].vertices;
        polygons.push_back(polygon);
    }
    return polygons;
}

} // namespace polygon_decomposition_internal

std::vector<Polygon> TriangulateEarClipping(const Polygon& polygon)
{
    const std::vector<polygon_decomposition_internal::IndexedPolygonPiece> triangles =
        polygon_decomposition_internal::TriangulateEarClippingIndexed(polygon);
    return polygon_decomposition_internal::ConvertIndexedToPolygons(triangles);
}

std::vector<Polygon> MergeTrianglesHertelMehlhorn(const std::vector<Polygon>& triangles)
{
    std::vector<polygon_decomposition_internal::IndexedPolygonPiece> indexed_pieces =
        polygon_decomposition_internal::ConvertPolygonsToIndexed(triangles);
    indexed_pieces = polygon_decomposition_internal::MergeIndexedPieces(indexed_pieces);
    return polygon_decomposition_internal::ConvertIndexedToPolygons(indexed_pieces);
}

std::vector<Polygon> DecomposeToConvexPieces(const Polygon& polygon)
{
    const std::vector<polygon_decomposition_internal::IndexedPolygonPiece> triangles =
        polygon_decomposition_internal::TriangulateEarClippingIndexed(polygon);
    if (triangles.empty()) {
        return std::vector<Polygon>();
    }

    std::vector<polygon_decomposition_internal::IndexedPolygonPiece> pieces =
        polygon_decomposition_internal::MergeIndexedPieces(triangles);
    return polygon_decomposition_internal::ConvertIndexedToPolygons(pieces);
}
