#!/usr/bin/env python3

from __future__ import annotations

import math
from dataclasses import dataclass
from pathlib import Path
from typing import Sequence

from shapely.geometry import GeometryCollection, MultiPoint, MultiPolygon, Point, Polygon
from shapely.ops import triangulate, unary_union
from shapely.validation import make_valid

try:
    from earcut.earcut import earcut as earcut_triangulate
except ImportError:
    earcut_triangulate = None


DEFAULT_CONTAINS_EPS = 1e-12
DEFAULT_DEDUP_EPS = 1e-10


@dataclass(frozen=True)
class Vec2:
    x: float
    y: float

    def __add__(self, other: "Vec2") -> "Vec2":
        return Vec2(self.x + other.x, self.y + other.y)

    def __sub__(self, other: "Vec2") -> "Vec2":
        return Vec2(self.x - other.x, self.y - other.y)

    def __mul__(self, scalar: float) -> "Vec2":
        return Vec2(self.x * scalar, self.y * scalar)

    def norm(self) -> float:
        return math.hypot(self.x, self.y)

    def as_tuple(self) -> tuple[float, float]:
        return (self.x, self.y)


@dataclass(frozen=True)
class DatasetSpec:
    name: str
    input_path: Path
    output_path: Path


@dataclass(frozen=True)
class OfflineInput:
    polygon_a: list[Vec2]
    polygon_b: list[Vec2]
    queries: list[Vec2]


class ValidationError(AssertionError):
    pass


def parse_vec(tokens: Sequence[str], line_hint: str) -> Vec2:
    if len(tokens) != 2:
        raise ValidationError(f"{line_hint}: expected 2 numbers but got {len(tokens)} token(s)")
    return Vec2(float(tokens[0]), float(tokens[1]))


def parse_polygon_line(line: str, vertex_count: int, line_hint: str) -> list[Vec2]:
    tokens = line.split()
    expected = vertex_count * 2
    if len(tokens) != expected:
        raise ValidationError(f"{line_hint}: expected {expected} numbers but got {len(tokens)}")

    vertices: list[Vec2] = []
    for i in range(0, expected, 2):
        vertices.append(Vec2(float(tokens[i]), float(tokens[i + 1])))
    return vertices


def read_offline_input(path: Path) -> OfflineInput:
    if not path.is_file():
        raise ValidationError(f"missing input file: {path}")

    raw_lines = [line.strip() for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if len(raw_lines) < 4:
        raise ValidationError(f"{path}: expected at least 4 non-empty lines")

    first_tokens = raw_lines[0].split()
    if len(first_tokens) != 2:
        raise ValidationError(f"{path}: first line must contain exactly 2 integers")

    vertex_count_a = int(first_tokens[0])
    vertex_count_b = int(first_tokens[1])
    polygon_a = parse_polygon_line(raw_lines[1], vertex_count_a, f"{path}: line 2")
    polygon_b = parse_polygon_line(raw_lines[2], vertex_count_b, f"{path}: line 3")

    query_count = int(raw_lines[3])
    if len(raw_lines) < 4 + query_count:
        raise ValidationError(
            f"{path}: expected {query_count} query lines but only found {max(len(raw_lines) - 4, 0)}"
        )

    queries: list[Vec2] = []
    for idx in range(query_count):
        queries.append(parse_vec(raw_lines[4 + idx].split(), f"{path}: line {5 + idx}"))

    return OfflineInput(polygon_a=polygon_a, polygon_b=polygon_b, queries=queries)


def read_answers(path: Path, expected_count: int) -> list[Vec2]:
    if not path.is_file():
        raise ValidationError(f"missing output file: {path}")

    raw_lines = [line.strip() for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if not raw_lines:
        raise ValidationError(f"{path}: output file is empty")

    answer_start = 0
    declared_count: int | None = None
    first_tokens = raw_lines[0].split()
    if len(first_tokens) == 1:
        try:
            declared_count = int(first_tokens[0])
            answer_start = 1
        except ValueError:
            declared_count = None

    if declared_count is not None and declared_count != expected_count:
        raise ValidationError(
            f"{path}: answer count mismatch, file says {declared_count} but input requires {expected_count}"
        )

    if len(raw_lines) < answer_start + expected_count:
        raise ValidationError(
            f"{path}: expected {expected_count} answer lines but only found {max(len(raw_lines) - answer_start, 0)}"
        )

    answers: list[Vec2] = []
    for idx in range(expected_count):
        line_no = answer_start + idx + 1
        answers.append(parse_vec(raw_lines[answer_start + idx].split(), f"{path}: line {line_no}"))
    return answers


def load_dataset_input(target: str, input_dir: Path, output_dir: Path) -> tuple[DatasetSpec, OfflineInput]:
    dataset = dataset_from_target(target, input_dir, output_dir)
    return dataset, read_offline_input(dataset.input_path)


def load_oracle_answers(path: Path, input_dir: Path, output_dir: Path) -> tuple[DatasetSpec, OfflineInput, list[Vec2]]:
    dataset = dataset_from_target(str(path), input_dir, output_dir)
    offline_input = read_offline_input(dataset.input_path)
    return dataset, offline_input, read_answers(path, len(offline_input.queries))


def write_answers(path: Path, answers: Sequence[Vec2], elapsed_nanoseconds: int = 0) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as output:
        output.write(f"{len(answers)}\n")
        for answer in answers:
            output.write(f"{answer.x:.5f} {answer.y:.5f}\n")
        output.write(f"{elapsed_nanoseconds}\n")


def signed_area(vertices: Sequence[Vec2]) -> float:
    area = 0.0
    for i in range(len(vertices)):
        current = vertices[i]
        next_vertex = vertices[(i + 1) % len(vertices)]
        area += current.x * next_vertex.y - next_vertex.x * current.y
    return area * 0.5


def ensure_ccw(vertices: Sequence[Vec2]) -> list[Vec2]:
    ordered = list(vertices)
    if signed_area(ordered) < 0.0:
        ordered.reverse()
    return ordered


def is_convex_polygon(vertices: Sequence[Vec2], eps: float = 1e-12) -> bool:
    if len(vertices) < 3:
        return False

    ordered = ensure_ccw(vertices)
    sign = 0
    for i in range(len(ordered)):
        a = ordered[i]
        b = ordered[(i + 1) % len(ordered)]
        c = ordered[(i + 2) % len(ordered)]
        turn = cross(b - a, c - b)
        if abs(turn) <= eps:
            continue
        current_sign = 1 if turn > 0.0 else -1
        if sign == 0:
            sign = current_sign
        elif sign != current_sign:
            return False
    return True


def rotate_to_lowest(vertices: Sequence[Vec2]) -> list[Vec2]:
    start = min(range(len(vertices)), key=lambda i: (vertices[i].y, vertices[i].x))
    return list(vertices[start:]) + list(vertices[:start])


def cross(a: Vec2, b: Vec2) -> float:
    return a.x * b.y - a.y * b.x


def dot(a: Vec2, b: Vec2) -> float:
    return a.x * b.x + a.y * b.y


def edge_vectors(vertices: Sequence[Vec2]) -> list[Vec2]:
    return [vertices[(i + 1) % len(vertices)] - vertices[i] for i in range(len(vertices))]


def convex_minkowski_sum(vertices_a: Sequence[Vec2], vertices_b: Sequence[Vec2]) -> list[Vec2]:
    ordered_a = rotate_to_lowest(ensure_ccw(vertices_a))
    ordered_b = rotate_to_lowest(ensure_ccw(vertices_b))
    edges_a = edge_vectors(ordered_a)
    edges_b = edge_vectors(ordered_b)

    i = 0
    j = 0
    result = [ordered_a[0] + ordered_b[0]]

    while i < len(edges_a) or j < len(edges_b):
        if i == len(edges_a):
            step = edges_b[j]
            j += 1
        elif j == len(edges_b):
            step = edges_a[i]
            i += 1
        else:
            turn = cross(edges_a[i], edges_b[j])
            if turn > 0.0:
                step = edges_a[i]
                i += 1
            elif turn < 0.0:
                step = edges_b[j]
                j += 1
            else:
                step = edges_a[i] + edges_b[j]
                i += 1
                j += 1
        result.append(result[-1] + step)

    if result[-1] == result[0]:
        result.pop()

    hull = MultiPoint([vertex.as_tuple() for vertex in result]).convex_hull
    if not isinstance(hull, Polygon):
        raise ValidationError("convex Minkowski sum did not produce a polygon")
    return [Vec2(x, y) for x, y in list(hull.exterior.coords)[:-1]]


def polygon_from_vertices(vertices: Sequence[Vec2]) -> Polygon:
    polygon = Polygon([vertex.as_tuple() for vertex in vertices])
    if not polygon.is_valid:
        polygon = make_valid(polygon)
    if not isinstance(polygon, Polygon):
        raise ValidationError("input polygon is invalid or self-intersecting")
    if polygon.is_empty or polygon.area <= 0.0:
        raise ValidationError("input polygon has zero area")
    return polygon


def reflected_polygon(vertices: Sequence[Vec2]) -> list[Vec2]:
    return [Vec2(-vertex.x, -vertex.y) for vertex in vertices]


def triangulate_simple_polygon(vertices: Sequence[Vec2]) -> list[list[Vec2]]:
    polygon = polygon_from_vertices(vertices)

    if earcut_triangulate is not None:
        flat = [coord for vertex in ensure_ccw(vertices) for coord in (vertex.x, vertex.y)]
        indices = earcut_triangulate(flat)
        if len(indices) % 3 != 0:
            raise ValidationError("earcut returned a non-triangular index list")

        ordered_vertices = ensure_ccw(vertices)
        triangles: list[list[Vec2]] = []
        for i in range(0, len(indices), 3):
            triangle = [
                ordered_vertices[indices[i]],
                ordered_vertices[indices[i + 1]],
                ordered_vertices[indices[i + 2]],
            ]
            if abs(signed_area(triangle)) <= DEFAULT_CONTAINS_EPS:
                continue
            triangles.append(ensure_ccw(triangle))
        if triangles:
            return triangles

    triangles = []
    for triangle_geom in triangulate(polygon):
        if not polygon.covers(triangle_geom):
            continue
        coords = [Vec2(x, y) for x, y in list(triangle_geom.exterior.coords)[:-1]]
        if len(coords) == 3:
            triangles.append(ensure_ccw(coords))

    if not triangles:
        raise ValidationError("failed to triangulate polygon")
    return triangles


def flatten_polygonal_geometries(geometry) -> list[Polygon]:
    if geometry.is_empty:
        return []
    if isinstance(geometry, Polygon):
        return [geometry]
    if isinstance(geometry, MultiPolygon):
        return list(geometry.geoms)
    if isinstance(geometry, GeometryCollection):
        polygons: list[Polygon] = []
        for geom in geometry.geoms:
            polygons.extend(flatten_polygonal_geometries(geom))
        return polygons
    return []


def normalize_polygonal_geometry(geometry):
    valid_geometry = make_valid(geometry)
    polygons = flatten_polygonal_geometries(valid_geometry)
    if not polygons:
        raise ValidationError("configuration space contains no polygonal area")
    merged = unary_union(polygons)
    if isinstance(merged, (Polygon, MultiPolygon)):
        return merged
    merged_polygons = flatten_polygonal_geometries(merged)
    if not merged_polygons:
        raise ValidationError("configuration space normalization failed")
    final_geometry = unary_union(merged_polygons)
    if not isinstance(final_geometry, (Polygon, MultiPolygon)):
        raise ValidationError("configuration space is not polygonal after normalization")
    return final_geometry


def configuration_space(polygon_a: Sequence[Vec2], polygon_b: Sequence[Vec2]):
    if not is_convex_polygon(polygon_a):
        raise ValidationError("polygon A must be convex for this oracle")

    reflected_b = reflected_polygon(polygon_b)
    if is_convex_polygon(reflected_b):
        diff_vertices = convex_minkowski_sum(polygon_a, reflected_b)
        return polygon_from_vertices(diff_vertices)

    nfp_pieces = []
    for triangle in triangulate_simple_polygon(reflected_b):
        piece_vertices = convex_minkowski_sum(polygon_a, triangle)
        nfp_pieces.append(polygon_from_vertices(piece_vertices))

    if not nfp_pieces:
        raise ValidationError("configuration space triangulation produced no pieces")
    return normalize_polygonal_geometry(unary_union(nfp_pieces))


def closest_point_on_segment(point: Vec2, seg_start: Vec2, seg_end: Vec2) -> Vec2:
    segment = seg_end - seg_start
    segment_len_sq = dot(segment, segment)
    if segment_len_sq == 0.0:
        return seg_start

    projection = dot(point - seg_start, segment) / segment_len_sq
    projection = min(1.0, max(0.0, projection))
    return Vec2(seg_start.x + segment.x * projection, seg_start.y + segment.y * projection)


def boundary_segments(geometry) -> list[tuple[Vec2, Vec2]]:
    segments: list[tuple[Vec2, Vec2]] = []
    for polygon in flatten_polygonal_geometries(geometry):
        rings = [polygon.exterior, *polygon.interiors]
        for ring in rings:
            coords = list(ring.coords)
            segments.extend(
                (Vec2(coords[i][0], coords[i][1]), Vec2(coords[i + 1][0], coords[i + 1][1]))
                for i in range(len(coords) - 1)
            )
    return segments


def deduplicate_points(points: Sequence[Vec2], eps: float) -> list[Vec2]:
    unique: list[Vec2] = []
    for point in points:
        if all((point - existing).norm() > eps for existing in unique):
            unique.append(point)
    return unique


def exact_contact_points(geometry, query: Vec2, exact_eps: float) -> tuple[float, list[Vec2]]:
    min_distance = math.inf
    closest_points: list[Vec2] = []

    for seg_start, seg_end in boundary_segments(geometry):
        candidate = closest_point_on_segment(query, seg_start, seg_end)
        distance = (candidate - query).norm()
        if distance + exact_eps < min_distance:
            min_distance = distance
            closest_points = [candidate]
        elif abs(distance - min_distance) <= exact_eps:
            closest_points.append(candidate)

    dedup_eps = max(exact_eps * 10.0, DEFAULT_DEDUP_EPS)
    return min_distance, deduplicate_points(closest_points, dedup_eps)


def exact_mtvs(geometry, query: Vec2, contains_eps: float = DEFAULT_CONTAINS_EPS, exact_eps: float = DEFAULT_DEDUP_EPS) -> tuple[float, list[Vec2]]:
    query_point = Point(query.x, query.y)
    if (not geometry.contains(query_point)) or query_point.distance(geometry.boundary) <= contains_eps:
        return 0.0, [Vec2(0.0, 0.0)]

    min_distance, contact_points = exact_contact_points(geometry, query, exact_eps)
    return min_distance, [contact_point - query for contact_point in contact_points]


def representative_mtv(geometry, query: Vec2, contains_eps: float = DEFAULT_CONTAINS_EPS, exact_eps: float = DEFAULT_DEDUP_EPS) -> Vec2:
    min_distance, exact_vectors = exact_mtvs(geometry, query, contains_eps=contains_eps, exact_eps=exact_eps)
    if min_distance <= contains_eps:
        return Vec2(0.0, 0.0)

    deduped = deduplicate_points(exact_vectors, max(exact_eps * 10.0, DEFAULT_DEDUP_EPS))
    return min(
        deduped,
        key=lambda vector: (round(vector.x, 15), round(vector.y, 15), vector.x, vector.y),
    )


def oracle_answers(
    offline_input: OfflineInput,
    contains_eps: float = DEFAULT_CONTAINS_EPS,
    exact_eps: float = DEFAULT_DEDUP_EPS,
) -> list[Vec2]:
    nfp = configuration_space(offline_input.polygon_a, offline_input.polygon_b)
    return [
        representative_mtv(nfp, query, contains_eps=contains_eps, exact_eps=exact_eps)
        for query in offline_input.queries
    ]


def nearly_equal_vecs(lhs: Sequence[Vec2], rhs: Sequence[Vec2], eps: float = 1e-9) -> bool:
    if len(lhs) != len(rhs):
        return False
    return all((left - right).norm() <= eps for left, right in zip(lhs, rhs))


def dataset_from_target(target: str, input_dir: Path, output_dir: Path) -> DatasetSpec:
    path = Path(target)
    if path.suffix == ".in":
        return DatasetSpec(path.stem, path, output_dir / f"{path.stem}.out")
    if path.suffix == ".out":
        return DatasetSpec(path.stem, input_dir / f"{path.stem}.in", path)
    return DatasetSpec(target, input_dir / f"{target}.in", output_dir / f"{target}.out")
