#!/usr/bin/env python3

from __future__ import annotations

import argparse
import math
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Sequence

from shapely.affinity import translate
from shapely.geometry import MultiPoint, Point, Polygon


@dataclass(frozen=True)
class Vec2:
    x: float
    y: float

    def __add__(self, other: "Vec2") -> "Vec2":
        return Vec2(self.x + other.x, self.y + other.y)

    def __sub__(self, other: "Vec2") -> "Vec2":
        return Vec2(self.x - other.x, self.y - other.y)

    def norm(self) -> float:
        return math.hypot(self.x, self.y)


@dataclass(frozen=True)
class Dataset:
    name: str
    input_path: Path
    output_path: Path


@dataclass(frozen=True)
class OfflineInput:
    polygon_a: list[Vec2]
    polygon_b: list[Vec2]
    queries: list[Vec2]


@dataclass(frozen=True)
class Tolerances:
    vector_eps: float
    exact_eps: float


@dataclass(frozen=True)
class CaseFailure:
    case_index: int
    query: Vec2
    answer: Vec2
    nearest_exact_vector: Vec2
    best_vector_error: float
    exact_length: float
    final_gap: float
    final_overlap_area: float
    final_boundary_distance: float

    def message(self, vector_eps: float) -> str:
        return (
            f"case {self.case_index}: vector error={self.best_vector_error:.10f} "
            f"exceeds {vector_eps:.10f}, exact_len={self.exact_length:.10f}, "
            f"gap={self.final_gap:.10f}, overlap_area={self.final_overlap_area:.10f}, "
            f"boundary_distance={self.final_boundary_distance:.10f}"
        )


class ValidationError(AssertionError):
    pass


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Validate offline Huawei contest outputs with Shapely. "
            "By default it checks every dataset that exists in output/*.out."
        )
    )
    parser.add_argument(
        "targets",
        nargs="*",
        help=(
            "Dataset names, .in paths, or .out paths. "
            "If omitted, every output/*.out file is validated."
        ),
    )
    parser.add_argument("--input-dir", default="data", help="Directory that contains *.in files.")
    parser.add_argument("--output-dir", default="output", help="Directory that contains *.out files.")
    parser.add_argument(
        "--vector-eps",
        type=float,
        default=1e-4,
        help="Maximum allowed Euclidean error to an exact MTV, matching the official formula.",
    )
    parser.add_argument(
        "--exact-eps",
        type=float,
        default=1e-10,
        help="Numerical epsilon used when enumerating exact closest points on the NFP boundary.",
    )
    parser.add_argument(
        "--fail-fast",
        action="store_true",
        help="Stop after the first failing case.",
    )
    parser.add_argument(
        "--figures-dir",
        default="figures",
        help="Directory used to store rendered images for failing cases.",
    )
    parser.add_argument(
        "--max-failure-figures-per-dataset",
        type=int,
        default=5,
        help="Maximum number of failure figures to save for each dataset.",
    )
    return parser.parse_args()


def discover_datasets(args: argparse.Namespace) -> list[Dataset]:
    input_dir = Path(args.input_dir)
    output_dir = Path(args.output_dir)

    if args.targets:
        datasets: list[Dataset] = []
        for target in args.targets:
            path = Path(target)
            if path.suffix == ".in":
                datasets.append(Dataset(path.stem, path, output_dir / f"{path.stem}.out"))
            elif path.suffix == ".out":
                datasets.append(Dataset(path.stem, input_dir / f"{path.stem}.in", path))
            else:
                datasets.append(Dataset(target, input_dir / f"{target}.in", output_dir / f"{target}.out"))
        return datasets

    return [
        Dataset(output_path.stem, input_dir / f"{output_path.stem}.in", output_path)
        for output_path in sorted(output_dir.glob("*.out"))
    ]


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
    ordered_a = rotate_to_lowest(vertices_a)
    ordered_b = rotate_to_lowest(vertices_b)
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

    hull = MultiPoint([(vertex.x, vertex.y) for vertex in result]).convex_hull
    hull_coords = list(hull.exterior.coords)[:-1]
    return [Vec2(x, y) for x, y in hull_coords]


def configuration_space(polygon_a: Sequence[Vec2], polygon_b: Sequence[Vec2]) -> Polygon:
    reflected_b = [Vec2(-vertex.x, -vertex.y) for vertex in polygon_b]
    diff_vertices = convex_minkowski_sum(polygon_a, reflected_b)
    return Polygon([(vertex.x, vertex.y) for vertex in diff_vertices])


def polygon_from_vertices(vertices: Sequence[Vec2]) -> Polygon:
    polygon = Polygon([(vertex.x, vertex.y) for vertex in vertices])
    if not polygon.is_valid:
        raise ValidationError("input polygon is invalid")
    return polygon


def closest_point_on_segment(point: Vec2, seg_start: Vec2, seg_end: Vec2) -> Vec2:
    segment = seg_end - seg_start
    segment_len_sq = dot(segment, segment)
    if segment_len_sq == 0.0:
        return seg_start

    projection = dot(point - seg_start, segment) / segment_len_sq
    projection = min(1.0, max(0.0, projection))
    return Vec2(seg_start.x + segment.x * projection, seg_start.y + segment.y * projection)


def boundary_segments(polygon: Polygon) -> list[tuple[Vec2, Vec2]]:
    coords = list(polygon.exterior.coords)
    return [
        (Vec2(coords[i][0], coords[i][1]), Vec2(coords[i + 1][0], coords[i + 1][1]))
        for i in range(len(coords) - 1)
    ]


def deduplicate_points(points: Sequence[Vec2], eps: float) -> list[Vec2]:
    unique: list[Vec2] = []
    for point in points:
        if all((point - existing).norm() > eps for existing in unique):
            unique.append(point)
    return unique


def exact_contact_points(cspace: Polygon, query: Vec2, exact_eps: float) -> tuple[float, list[Vec2]]:
    min_distance = math.inf
    closest_points: list[Vec2] = []

    for seg_start, seg_end in boundary_segments(cspace):
        candidate = closest_point_on_segment(query, seg_start, seg_end)
        distance = (candidate - query).norm()
        if distance + exact_eps < min_distance:
            min_distance = distance
            closest_points = [candidate]
        elif abs(distance - min_distance) <= exact_eps:
            closest_points.append(candidate)

    dedup_eps = max(exact_eps * 10.0, 1e-12)
    return min_distance, deduplicate_points(closest_points, dedup_eps)


def exact_mtvs(cspace: Polygon, query: Vec2, exact_eps: float) -> tuple[float, list[Vec2]]:
    query_point = Point(query.x, query.y)
    if not cspace.contains(query_point):
        return 0.0, [Vec2(0.0, 0.0)]

    min_distance, contact_points = exact_contact_points(cspace, query, exact_eps)
    return min_distance, [contact_point - query for contact_point in contact_points]


def evaluate_case(
    case_index: int,
    query: Vec2,
    answer: Vec2,
    polygon_a: Polygon,
    polygon_b: Polygon,
    cspace: Polygon,
    tol: Tolerances,
) -> CaseFailure | None:
    moved_b = translate(polygon_b, xoff=query.x, yoff=query.y)
    final_b = translate(moved_b, xoff=answer.x, yoff=answer.y)
    final_point = Vec2(query.x + answer.x, query.y + answer.y)
    exact_length, exact_vectors = exact_mtvs(cspace, query, tol.exact_eps)
    nearest_exact_vector = min(exact_vectors, key=lambda exact_vector: (answer - exact_vector).norm())
    best_vector_error = (answer - nearest_exact_vector).norm()
    if best_vector_error <= tol.vector_eps:
        return None

    final_boundary_distance = Point(final_point.x, final_point.y).distance(cspace.boundary)
    final_gap = polygon_a.distance(final_b)
    final_overlap_area = polygon_a.intersection(final_b).area
    return CaseFailure(
        case_index=case_index,
        query=query,
        answer=answer,
        nearest_exact_vector=nearest_exact_vector,
        best_vector_error=best_vector_error,
        exact_length=exact_length,
        final_gap=final_gap,
        final_overlap_area=final_overlap_area,
        final_boundary_distance=final_boundary_distance,
    )


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def format_float(value: float) -> str:
    return f"{value:.10f}"


def save_failure_figure(dataset: Dataset, failure: CaseFailure, figures_dir: Path) -> Path | None:
    visualize_script = repo_root() / "tools" / "Visualize.py"
    output_path = figures_dir / f"{dataset.name}_case_{failure.case_index:05d}.png"
    footer = (
        f"vector_error={failure.best_vector_error:.6g}, "
        f"gap={failure.final_gap:.6g}, overlap={failure.final_overlap_area:.6g}"
    )

    command = [
        sys.executable,
        str(visualize_script),
        "--input-file",
        str(dataset.input_path),
        "--case-index",
        str(failure.case_index),
        "--answer",
        format_float(failure.answer.x),
        format_float(failure.answer.y),
        "--expected",
        format_float(failure.nearest_exact_vector.x),
        format_float(failure.nearest_exact_vector.y),
        "--output",
        str(output_path),
        "--title-prefix",
        f"{dataset.name} case {failure.case_index}",
        "--footer",
        footer,
    ]

    try:
        subprocess.run(
            command,
            cwd=repo_root(),
            check=True,
            capture_output=True,
            text=True,
        )
    except subprocess.CalledProcessError as exc:
        stderr = exc.stderr.strip() if exc.stderr else "unknown error"
        print(
            f"[WARN] failed to render figure for {dataset.name} case {failure.case_index}: {stderr}",
            file=sys.stderr,
        )
        return None

    return output_path


def validate_dataset(
    dataset: Dataset,
    tol: Tolerances,
    figures_dir: Path,
    fail_fast: bool,
    max_failure_figures_per_dataset: int,
) -> tuple[int, list[str]]:
    offline_input = read_offline_input(dataset.input_path)
    answers = read_answers(dataset.output_path, len(offline_input.queries))

    polygon_a = polygon_from_vertices(offline_input.polygon_a)
    polygon_b = polygon_from_vertices(offline_input.polygon_b)
    cspace = configuration_space(offline_input.polygon_a, offline_input.polygon_b)
    failure_messages: list[str] = []
    saved_figure_count = 0

    for case_index, (query, answer) in enumerate(zip(offline_input.queries, answers), start=1):
        failure = evaluate_case(case_index, query, answer, polygon_a, polygon_b, cspace, tol)
        if failure is None:
            continue

        figure_path: Path | None = None
        if saved_figure_count < max_failure_figures_per_dataset:
            figure_path = save_failure_figure(dataset, failure, figures_dir)
            if figure_path is not None:
                saved_figure_count += 1
        message = failure.message(tol.vector_eps)
        if figure_path is not None:
            message = f"{message}, figure={figure_path}"
        failure_messages.append(message)
        if fail_fast:
            break

    return len(offline_input.queries), failure_messages


def main() -> int:
    args = parse_args()
    tol = Tolerances(
        vector_eps=args.vector_eps,
        exact_eps=args.exact_eps,
    )
    figures_dir = Path(args.figures_dir)

    datasets = discover_datasets(args)
    if not datasets:
        print("No datasets found to validate.", file=sys.stderr)
        return 1

    checked_datasets = 0
    checked_cases = 0
    failed_datasets = 0

    for dataset in datasets:
        try:
            case_count, failure_messages = validate_dataset(
                dataset,
                tol,
                figures_dir,
                args.fail_fast,
                args.max_failure_figures_per_dataset,
            )
        except ValidationError as exc:
            print(f"[FAIL] {dataset.name}: {exc}", file=sys.stderr)
            failed_datasets += 1
            if args.fail_fast:
                return 1
            continue

        if failure_messages:
            failed_datasets += 1
            print(
                f"[FAIL] {dataset.name}: {len(failure_messages)}/{case_count} failing case(s)",
                file=sys.stderr,
            )
            for message in failure_messages:
                print(f"  - {message}", file=sys.stderr)
            if args.fail_fast:
                return 1
            continue

        checked_datasets += 1
        checked_cases += case_count
        print(f"[PASS] {dataset.name}: {case_count} cases")

    if failed_datasets:
        print(
            f"Checked {checked_datasets}/{len(datasets)} datasets, {checked_cases} passing cases.",
            file=sys.stderr,
        )
        return 1

    print(f"Checked {checked_datasets} dataset(s), {checked_cases} case(s).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
