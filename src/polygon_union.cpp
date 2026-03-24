#include "polygon_union.h"

#include "geometry_constants.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace polygon_union_internal {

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

struct SegmentKey {
    QuantizedPointKey first;
    QuantizedPointKey second;

    bool operator<(const SegmentKey& other) const
    {
        if (first < other.first) {
            return true;
        }
        if (other.first < first) {
            return false;
        }
        return second < other.second;
    }
};

struct RawSegment {
    Vector2D start;
    Vector2D end;
};

struct DirectedBoundaryEdge {
    Vector2D start;
    Vector2D end;
    int start_vertex_id;
    int end_vertex_id;
    double angle;
};

struct PointAccumulator {
    Vector2D representative;
    int count;
};

struct BBox {
    double min_x;
    double min_y;
    double max_x;
    double max_y;
};

double Dot(const Vector2D& lhs, const Vector2D& rhs)
{
    return lhs.Dot(rhs);
}

double Cross(const Vector2D& lhs, const Vector2D& rhs)
{
    return lhs.Cross(rhs);
}

double SignedArea(const std::vector<Vector2D>& vertices)
{
    double area = 0.0;
    for (size_t i = 0; i < vertices.size(); ++i) {
        area += vertices[i].Cross(vertices[(i + 1) % vertices.size()]);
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

bool PointOnSegment(const Vector2D& point, const Vector2D& seg_start, const Vector2D& seg_end, double epsilon)
{
    const Vector2D segment = seg_end - seg_start;
    const Vector2D to_point = point - seg_start;
    if (std::abs(segment.Cross(to_point)) > epsilon) {
        return false;
    }

    const double dot = to_point.Dot(segment);
    if (dot < -epsilon) {
        return false;
    }

    const double segment_length_sq = segment.LengthSquared();
    if (dot - segment_length_sq > epsilon) {
        return false;
    }

    return true;
}

bool PointInConvexPolygonStrict(const Polygon& polygon, const Vector2D& point)
{
    if (polygon.vertices.size() < 3) {
        return false;
    }

    for (size_t i = 0; i < polygon.vertices.size(); ++i) {
        const Vector2D& start = polygon.vertices[i];
        const Vector2D& end = polygon.vertices[(i + 1) % polygon.vertices.size()];
        if ((end - start).Cross(point - start) <= geometry_constants::kBoundaryEpsilon) {
            return false;
        }
    }

    return true;
}

int ComputeRingWindingNumber(const Ring& ring, const Vector2D& point)
{
    int winding_number = 0;
    for (size_t i = 0; i < ring.vertices.size(); ++i) {
        const Vector2D& current = ring.vertices[i];
        const Vector2D& next = ring.vertices[(i + 1) % ring.vertices.size()];

        if (PointOnSegment(point, current, next, geometry_constants::kBoundaryEpsilon)) {
            return 0;
        }

        if (current.y <= point.y) {
            if (next.y > point.y && (next - current).Cross(point - current) > geometry_constants::kGeomEpsilon) {
                ++winding_number;
            }
        } else if (next.y <= point.y
                   && (next - current).Cross(point - current) < -geometry_constants::kGeomEpsilon) {
            --winding_number;
        }
    }
    return winding_number;
}

bool RingContainsBoundaryPoint(const Ring& ring, const Vector2D& point)
{
    for (size_t i = 0; i < ring.vertices.size(); ++i) {
        if (PointOnSegment(
                point,
                ring.vertices[i],
                ring.vertices[(i + 1) % ring.vertices.size()],
                geometry_constants::kBoundaryEpsilon)) {
            return true;
        }
    }
    return false;
}

void RemoveConsecutiveDuplicates(std::vector<Vector2D>& vertices)
{
    if (vertices.empty()) {
        return;
    }

    std::vector<Vector2D> cleaned;
    cleaned.reserve(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        if (!cleaned.empty() && PointsEquivalent(cleaned.back(), vertices[i])) {
            continue;
        }
        cleaned.push_back(vertices[i]);
    }

    if (cleaned.size() > 1 && PointsEquivalent(cleaned.front(), cleaned.back())) {
        cleaned.pop_back();
    }
    vertices.swap(cleaned);
}

void RemoveCollinearVertices(std::vector<Vector2D>& vertices)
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
            if (std::abs((curr - prev).Cross(next - curr)) <= geometry_constants::kGeomEpsilon) {
                vertices.erase(vertices.begin() + static_cast<std::ptrdiff_t>(i));
                changed = true;
                break;
            }
        }
    }
}

Ring NormalizeRing(Ring ring)
{
    RemoveConsecutiveDuplicates(ring.vertices);
    RemoveCollinearVertices(ring.vertices);
    return ring;
}

BBox ComputeBoundingBox(const std::vector<RawSegment>& segments)
{
    BBox box;
    box.min_x = std::numeric_limits<double>::infinity();
    box.min_y = std::numeric_limits<double>::infinity();
    box.max_x = -std::numeric_limits<double>::infinity();
    box.max_y = -std::numeric_limits<double>::infinity();

    for (size_t i = 0; i < segments.size(); ++i) {
        box.min_x = std::min(box.min_x, std::min(segments[i].start.x, segments[i].end.x));
        box.min_y = std::min(box.min_y, std::min(segments[i].start.y, segments[i].end.y));
        box.max_x = std::max(box.max_x, std::max(segments[i].start.x, segments[i].end.x));
        box.max_y = std::max(box.max_y, std::max(segments[i].start.y, segments[i].end.y));
    }

    if (!std::isfinite(box.min_x)) {
        box.min_x = box.min_y = box.max_x = box.max_y = 0.0;
    }
    return box;
}

double ClampParameter(double value)
{
    if (value < 0.0) {
        return 0.0;
    }
    if (value > 1.0) {
        return 1.0;
    }
    return value;
}

void AddUniqueParameter(std::vector<double>* parameters, double value)
{
    const double clamped = ClampParameter(value);
    for (size_t i = 0; i < parameters->size(); ++i) {
        if (std::abs((*parameters)[i] - clamped) <= geometry_constants::kTopologyEpsilon) {
            return;
        }
    }
    parameters->push_back(clamped);
}

Vector2D Interpolate(const RawSegment& segment, double t)
{
    return segment.start + (segment.end - segment.start) * t;
}

void AddSegmentIntersections(
    const RawSegment& segment1,
    const RawSegment& segment2,
    std::vector<double>* parameters1,
    std::vector<double>* parameters2)
{
    const Vector2D p = segment1.start;
    const Vector2D q = segment2.start;
    const Vector2D r = segment1.end - segment1.start;
    const Vector2D s = segment2.end - segment2.start;

    const double r_cross_s = Cross(r, s);
    const double q_minus_p_cross_r = Cross(q - p, r);

    if (std::abs(r_cross_s) <= geometry_constants::kGeomEpsilon) {
        if (std::abs(q_minus_p_cross_r) > geometry_constants::kGeomEpsilon) {
            return;
        }

        const double r_length_sq = r.LengthSquared();
        const double s_length_sq = s.LengthSquared();
        if (r_length_sq <= geometry_constants::kGeomEpsilon || s_length_sq <= geometry_constants::kGeomEpsilon) {
            return;
        }

        const double t0 = Dot(q - p, r) / r_length_sq;
        const double t1 = t0 + Dot(s, r) / r_length_sq;
        const double u0 = Dot(p - q, s) / s_length_sq;
        const double u1 = u0 + Dot(r, s) / s_length_sq;

        const double t_min = std::max(0.0, std::min(t0, t1));
        const double t_max = std::min(1.0, std::max(t0, t1));
        const double u_min = std::max(0.0, std::min(u0, u1));
        const double u_max = std::min(1.0, std::max(u0, u1));

        if (t_max + geometry_constants::kTopologyEpsilon < t_min
            || u_max + geometry_constants::kTopologyEpsilon < u_min) {
            return;
        }

        AddUniqueParameter(parameters1, t_min);
        AddUniqueParameter(parameters1, t_max);
        AddUniqueParameter(parameters2, u_min);
        AddUniqueParameter(parameters2, u_max);
        return;
    }

    const double t = Cross(q - p, s) / r_cross_s;
    const double u = Cross(q - p, r) / r_cross_s;
    if (t < -geometry_constants::kTopologyEpsilon || t > 1.0 + geometry_constants::kTopologyEpsilon
        || u < -geometry_constants::kTopologyEpsilon || u > 1.0 + geometry_constants::kTopologyEpsilon) {
        return;
    }

    AddUniqueParameter(parameters1, t);
    AddUniqueParameter(parameters2, u);
}

std::vector<RawSegment> FlattenSegments(const ComplexPolygon& polygon)
{
    std::vector<RawSegment> segments;
    for (size_t ring_group = 0; ring_group < 2; ++ring_group) {
        const std::vector<Ring>& rings = ring_group == 0 ? polygon.outer_rings : polygon.hole_rings;
        for (size_t ring_index = 0; ring_index < rings.size(); ++ring_index) {
            const Ring normalized = NormalizeRing(rings[ring_index]);
            if (normalized.vertices.size() < 2) {
                continue;
            }
            for (size_t i = 0; i < normalized.vertices.size(); ++i) {
                segments.push_back(RawSegment{
                    normalized.vertices[i], normalized.vertices[(i + 1) % normalized.vertices.size()]});
            }
        }
    }
    return segments;
}

std::vector<RawSegment> FlattenPolygonSegments(const std::vector<Polygon>& polygons)
{
    std::vector<RawSegment> segments;
    for (size_t polygon_index = 0; polygon_index < polygons.size(); ++polygon_index) {
        const Polygon& polygon = polygons[polygon_index];
        if (polygon.vertices.size() < 2) {
            continue;
        }
        for (size_t i = 0; i < polygon.vertices.size(); ++i) {
            segments.push_back(RawSegment{polygon.vertices[i], polygon.vertices[(i + 1) % polygon.vertices.size()]});
        }
    }
    return segments;
}

std::vector<DirectedBoundaryEdge> BuildBoundaryEdges(
    const std::vector<RawSegment>& segments,
    const ComplexPolygon& lhs,
    const ComplexPolygon& rhs)
{
    std::vector<DirectedBoundaryEdge> boundary_edges;
    if (segments.empty()) {
        return boundary_edges;
    }

    std::vector<std::vector<double> > split_parameters(segments.size(), std::vector<double>(1, 0.0));
    for (size_t i = 0; i < segments.size(); ++i) {
        split_parameters[i].push_back(1.0);
    }

    for (size_t i = 0; i < segments.size(); ++i) {
        for (size_t j = i + 1; j < segments.size(); ++j) {
            AddSegmentIntersections(segments[i], segments[j], &split_parameters[i], &split_parameters[j]);
        }
    }

    const BBox box = ComputeBoundingBox(segments);
    const double dx = box.max_x - box.min_x;
    const double dy = box.max_y - box.min_y;
    const double bbox_diag = std::sqrt(dx * dx + dy * dy);
    const double probe_delta = std::max(1.0, bbox_diag) * geometry_constants::kProbeDeltaScale;

    std::map<SegmentKey, DirectedBoundaryEdge> unique_edges;
    std::map<QuantizedPointKey, PointAccumulator> vertex_accumulators;
    int next_vertex_id = 0;
    std::map<QuantizedPointKey, int> point_to_vertex_id;

    for (size_t segment_index = 0; segment_index < segments.size(); ++segment_index) {
        std::vector<double>& parameters = split_parameters[segment_index];
        std::sort(parameters.begin(), parameters.end());
        std::vector<double> unique_parameters;
        for (size_t i = 0; i < parameters.size(); ++i) {
            if (unique_parameters.empty()
                || std::abs(parameters[i] - unique_parameters.back()) > geometry_constants::kTopologyEpsilon) {
                unique_parameters.push_back(parameters[i]);
            }
        }

        for (size_t i = 0; i + 1 < unique_parameters.size(); ++i) {
            const Vector2D start = Interpolate(segments[segment_index], unique_parameters[i]);
            const Vector2D end = Interpolate(segments[segment_index], unique_parameters[i + 1]);
            if ((end - start).LengthSquared()
                <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon) {
                continue;
            }

            const Vector2D midpoint = (start + end) * 0.5;
            const Vector2D direction = end - start;
            const double direction_length = direction.Length();
            if (direction_length <= geometry_constants::kBoundaryEpsilon) {
                continue;
            }

            const Vector2D left_normal(-direction.y / direction_length, direction.x / direction_length);
            const Vector2D left_probe = midpoint + left_normal * probe_delta;
            const Vector2D right_probe = midpoint - left_normal * probe_delta;

            const bool left_inside = ComplexPolygonContainsStrict(lhs, left_probe)
                || ComplexPolygonContainsStrict(rhs, left_probe);
            const bool right_inside = ComplexPolygonContainsStrict(lhs, right_probe)
                || ComplexPolygonContainsStrict(rhs, right_probe);

            if (left_inside == right_inside) {
                continue;
            }

            DirectedBoundaryEdge edge;
            edge.start = left_inside ? start : end;
            edge.end = left_inside ? end : start;
            edge.angle = std::atan2(edge.end.y - edge.start.y, edge.end.x - edge.start.x);

            const QuantizedPointKey start_key = QuantizePoint(edge.start);
            const QuantizedPointKey end_key = QuantizePoint(edge.end);
            const SegmentKey segment_key =
                start_key < end_key ? SegmentKey{start_key, end_key} : SegmentKey{end_key, start_key};
            if (unique_edges.count(segment_key) != 0) {
                continue;
            }

            if (point_to_vertex_id.count(start_key) == 0) {
                point_to_vertex_id[start_key] = next_vertex_id++;
            }
            if (point_to_vertex_id.count(end_key) == 0) {
                point_to_vertex_id[end_key] = next_vertex_id++;
            }

            edge.start_vertex_id = point_to_vertex_id[start_key];
            edge.end_vertex_id = point_to_vertex_id[end_key];
            unique_edges[segment_key] = edge;
        }
    }

    boundary_edges.reserve(unique_edges.size());
    for (std::map<SegmentKey, DirectedBoundaryEdge>::const_iterator it = unique_edges.begin();
         it != unique_edges.end();
         ++it) {
        boundary_edges.push_back(it->second);
    }
    return boundary_edges;
}

std::vector<Ring> TraceLoops(const std::vector<DirectedBoundaryEdge>& edges)
{
    std::vector<Ring> loops;
    if (edges.empty()) {
        return loops;
    }

    std::map<int, std::vector<int> > outgoing_edges;
    for (size_t i = 0; i < edges.size(); ++i) {
        outgoing_edges[edges[i].start_vertex_id].push_back(static_cast<int>(i));
    }

    for (std::map<int, std::vector<int> >::iterator it = outgoing_edges.begin(); it != outgoing_edges.end(); ++it) {
        std::vector<int>& outgoing = it->second;
        std::sort(
            outgoing.begin(),
            outgoing.end(),
            [&edges](int lhs_index, int rhs_index) { return edges[lhs_index].angle < edges[rhs_index].angle; });
    }

    std::vector<bool> used(edges.size(), false);
    for (size_t edge_index = 0; edge_index < edges.size(); ++edge_index) {
        if (used[edge_index]) {
            continue;
        }

        Ring ring;
        int start_edge_index = static_cast<int>(edge_index);
        int current_edge_index = start_edge_index;
        size_t guard = 0;
        while (guard < edges.size() * 2) {
            ++guard;
            if (used[current_edge_index]) {
                break;
            }

            used[current_edge_index] = true;
            const DirectedBoundaryEdge& edge = edges[current_edge_index];
            if (ring.vertices.empty()) {
                ring.vertices.push_back(edge.start);
            }
            ring.vertices.push_back(edge.end);

            const std::vector<int>& outgoing = outgoing_edges[edge.end_vertex_id];
            const double reverse_angle = std::atan2(edge.start.y - edge.end.y, edge.start.x - edge.end.x);
            int next_edge_index = -1;

            std::vector<std::pair<double, int> > ordered;
            ordered.reserve(outgoing.size());
            for (size_t i = 0; i < outgoing.size(); ++i) {
                ordered.push_back(std::make_pair(edges[outgoing[i]].angle, outgoing[i]));
            }

            std::sort(ordered.begin(), ordered.end());
            size_t position = ordered.size();
            for (size_t i = 0; i < ordered.size(); ++i) {
                if (ordered[i].first >= reverse_angle - geometry_constants::kTopologyEpsilon) {
                    position = i;
                    break;
                }
            }

            for (size_t offset = 0; offset < ordered.size(); ++offset) {
                const size_t candidate_position =
                    (position + ordered.size() - 1 - offset) % ordered.size();
                const int candidate_edge = ordered[candidate_position].second;
                if (!used[candidate_edge] || candidate_edge == start_edge_index) {
                    next_edge_index = candidate_edge;
                    break;
                }
            }

            if (next_edge_index < 0 || next_edge_index == start_edge_index) {
                break;
            }
            current_edge_index = next_edge_index;
        }

        if (!ring.vertices.empty() && PointsEquivalent(ring.vertices.front(), ring.vertices.back())) {
            ring.vertices.pop_back();
        }

        ring = NormalizeRing(ring);
        if (ring.vertices.size() >= 3
            && std::abs(SignedArea(ring.vertices)) > geometry_constants::kAreaEpsilon) {
            loops.push_back(ring);
        }
    }

    return loops;
}

ComplexPolygon MakeEmptyComplexPolygon()
{
    return ComplexPolygon();
}

ComplexPolygon BuildComplexPolygonFromLoops(const std::vector<Ring>& loops)
{
    ComplexPolygon result;
    for (size_t i = 0; i < loops.size(); ++i) {
        const double area = SignedArea(loops[i].vertices);
        if (area > geometry_constants::kAreaEpsilon) {
            result.outer_rings.push_back(loops[i]);
        } else if (area < -geometry_constants::kAreaEpsilon) {
            result.hole_rings.push_back(loops[i]);
        }
    }
    return result;
}

ComplexPolygon UnionPolygonLists(const std::vector<RawSegment>& lhs_segments, const ComplexPolygon& lhs, const ComplexPolygon& rhs)
{
    const std::vector<DirectedBoundaryEdge> boundary_edges = BuildBoundaryEdges(lhs_segments, lhs, rhs);
    const std::vector<Ring> loops = TraceLoops(boundary_edges);
    return BuildComplexPolygonFromLoops(loops);
}

std::vector<BoundarySegment> BuildBoundarySegmentsFromRawSegments(
    const std::vector<RawSegment>& segments,
    const std::vector<Polygon>& polygons)
{
    std::vector<BoundarySegment> boundary_segments;
    if (segments.empty()) {
        return boundary_segments;
    }

    std::vector<std::vector<double> > split_parameters(segments.size(), std::vector<double>(1, 0.0));
    for (size_t i = 0; i < segments.size(); ++i) {
        split_parameters[i].push_back(1.0);
    }

    for (size_t i = 0; i < segments.size(); ++i) {
        for (size_t j = i + 1; j < segments.size(); ++j) {
            AddSegmentIntersections(segments[i], segments[j], &split_parameters[i], &split_parameters[j]);
        }
    }

    const BBox box = ComputeBoundingBox(segments);
    const double dx = box.max_x - box.min_x;
    const double dy = box.max_y - box.min_y;
    const double bbox_diag = std::sqrt(dx * dx + dy * dy);
    const double probe_delta = std::max(1.0, bbox_diag) * geometry_constants::kProbeDeltaScale;

    std::map<SegmentKey, BoundarySegment> unique_segments;
    for (size_t segment_index = 0; segment_index < segments.size(); ++segment_index) {
        std::vector<double>& parameters = split_parameters[segment_index];
        std::sort(parameters.begin(), parameters.end());

        std::vector<double> unique_parameters;
        for (size_t i = 0; i < parameters.size(); ++i) {
            if (unique_parameters.empty()
                || std::abs(parameters[i] - unique_parameters.back()) > geometry_constants::kTopologyEpsilon) {
                unique_parameters.push_back(parameters[i]);
            }
        }

        for (size_t i = 0; i + 1 < unique_parameters.size(); ++i) {
            const Vector2D start = Interpolate(segments[segment_index], unique_parameters[i]);
            const Vector2D end = Interpolate(segments[segment_index], unique_parameters[i + 1]);
            if ((end - start).LengthSquared()
                <= geometry_constants::kBoundaryEpsilon * geometry_constants::kBoundaryEpsilon) {
                continue;
            }

            const Vector2D midpoint = (start + end) * 0.5;
            const Vector2D direction = end - start;
            const double direction_length = direction.Length();
            if (direction_length <= geometry_constants::kBoundaryEpsilon) {
                continue;
            }

            const Vector2D left_normal(-direction.y / direction_length, direction.x / direction_length);
            const Vector2D left_probe = midpoint + left_normal * probe_delta;
            const Vector2D right_probe = midpoint - left_normal * probe_delta;
            const bool left_inside = ConvexPolygonsUnionContainsStrict(polygons, left_probe);
            const bool right_inside = ConvexPolygonsUnionContainsStrict(polygons, right_probe);
            if (left_inside == right_inside) {
                continue;
            }

            const Vector2D oriented_start = left_inside ? start : end;
            const Vector2D oriented_end = left_inside ? end : start;
            const QuantizedPointKey start_key = QuantizePoint(oriented_start);
            const QuantizedPointKey end_key = QuantizePoint(oriented_end);
            const SegmentKey segment_key =
                start_key < end_key ? SegmentKey{start_key, end_key} : SegmentKey{end_key, start_key};
            if (unique_segments.count(segment_key) != 0) {
                continue;
            }
            unique_segments[segment_key] = BoundarySegment(oriented_start, oriented_end);
        }
    }

    boundary_segments.reserve(unique_segments.size());
    for (std::map<SegmentKey, BoundarySegment>::const_iterator it = unique_segments.begin();
         it != unique_segments.end();
         ++it) {
        boundary_segments.push_back(it->second);
    }
    return boundary_segments;
}

} // namespace polygon_union_internal

ComplexPolygon MakeComplexPolygonFromPolygon(const Polygon& polygon)
{
    Ring ring;
    ring.vertices = polygon.vertices;
    ring = polygon_union_internal::NormalizeRing(ring);
    ComplexPolygon complex_polygon;
    if (ring.vertices.size() < 3) {
        return complex_polygon;
    }

    if (polygon_union_internal::SignedArea(ring.vertices) < 0.0) {
        std::reverse(ring.vertices.begin(), ring.vertices.end());
    }
    complex_polygon.outer_rings.push_back(ring);
    return complex_polygon;
}

bool ComplexPolygonContainsStrict(const ComplexPolygon& polygon, const Vector2D& point)
{
    int winding_number = 0;
    for (size_t i = 0; i < polygon.outer_rings.size(); ++i) {
        if (polygon_union_internal::RingContainsBoundaryPoint(polygon.outer_rings[i], point)) {
            return false;
        }
        winding_number += polygon_union_internal::ComputeRingWindingNumber(polygon.outer_rings[i], point);
    }
    for (size_t i = 0; i < polygon.hole_rings.size(); ++i) {
        if (polygon_union_internal::RingContainsBoundaryPoint(polygon.hole_rings[i], point)) {
            return false;
        }
        winding_number += polygon_union_internal::ComputeRingWindingNumber(polygon.hole_rings[i], point);
    }
    return winding_number != 0;
}

bool ConvexPolygonsUnionContainsStrict(const std::vector<Polygon>& polygons, const Vector2D& point)
{
    for (size_t i = 0; i < polygons.size(); ++i) {
        if (polygon_union_internal::PointInConvexPolygonStrict(polygons[i], point)) {
            return true;
        }
    }
    return false;
}

std::vector<BoundarySegment> BuildUnionBoundarySegments(const std::vector<Polygon>& polygons)
{
    return polygon_union_internal::BuildBoundarySegmentsFromRawSegments(
        polygon_union_internal::FlattenPolygonSegments(polygons),
        polygons);
}

ComplexPolygon UnionPair(const ComplexPolygon& lhs, const ComplexPolygon& rhs)
{
    if (lhs.outer_rings.empty() && lhs.hole_rings.empty()) {
        return rhs;
    }
    if (rhs.outer_rings.empty() && rhs.hole_rings.empty()) {
        return lhs;
    }

    std::vector<polygon_union_internal::RawSegment> segments = polygon_union_internal::FlattenSegments(lhs);
    const std::vector<polygon_union_internal::RawSegment> rhs_segments = polygon_union_internal::FlattenSegments(rhs);
    segments.insert(segments.end(), rhs_segments.begin(), rhs_segments.end());

    return polygon_union_internal::UnionPolygonLists(segments, lhs, rhs);
}

ComplexPolygon UnionAllConvexPolygons(const std::vector<Polygon>& pieces)
{
    if (pieces.empty()) {
        return ComplexPolygon();
    }
    if (pieces.size() == 1) {
        return MakeComplexPolygonFromPolygon(pieces[0]);
    }

    const size_t mid = pieces.size() / 2;
    std::vector<Polygon> left_pieces(pieces.begin(), pieces.begin() + static_cast<std::ptrdiff_t>(mid));
    std::vector<Polygon> right_pieces(pieces.begin() + static_cast<std::ptrdiff_t>(mid), pieces.end());

    const ComplexPolygon left = UnionAllConvexPolygons(left_pieces);
    const ComplexPolygon right = UnionAllConvexPolygons(right_pieces);
    return UnionPair(left, right);
}
