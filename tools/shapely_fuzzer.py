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
from shapely.geometry import Polygon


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
    gap_eps: float
    area_eps: float


@dataclass(frozen=True)
class CaseMetrics:
    answer_norm: float
    initial_gap: float
    initial_overlap_area: float
    initial_touches: bool
    final_gap: float
    final_overlap_area: float
    final_touches: bool


@dataclass(frozen=True)
class CaseFailure:
    case_index: int
    query: Vec2
    answer: Vec2
    reason: str
    answer_norm: float
    initial_gap: float
    initial_overlap_area: float
    initial_touches: bool
    final_gap: float
    final_overlap_area: float
    final_touches: bool

    def message(self, tol: Tolerances) -> str:
        return (
            f"case {self.case_index}: {self.reason}, answer_norm={self.answer_norm:.10f}, "
            f"initial_gap={self.initial_gap:.10f}, initial_overlap={self.initial_overlap_area:.10f}, "
            f"initial_touches={self.initial_touches}, final_gap={self.final_gap:.10f}, "
            f"final_overlap={self.final_overlap_area:.10f}, final_touches={self.final_touches}, "
            f"vector_eps={tol.vector_eps:.10f}, gap_eps={tol.gap_eps:.10f}, area_eps={tol.area_eps:.10f}"
        )


class ValidationError(AssertionError):
    pass


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Validate offline Huawei contest outputs with Shapely. "
            "By default it checks every dataset that exists in output/*.out."
        ),
        epilog=(
            "Shorthand: `python tools/shapely_fuzzer.py practice_1 1 2 3` "
            "validates only cases 1/2/3 of practice_1 and saves their figures."
        ),
    )
    parser.add_argument(
        "targets",
        nargs="*",
        help=(
            "Dataset names, .in paths, or .out paths. "
            "If omitted, every output/*.out file is validated. "
            "If the first target is a dataset and all remaining positional values are positive integers, "
            "they are treated as 1-based case indices for that dataset."
        ),
    )
    parser.add_argument(
        "--cases",
        nargs="+",
        type=int,
        help="Explicit 1-based case indices. Requires exactly one dataset target.",
    )
    parser.add_argument("--input-dir", default="data", help="Directory that contains *.in files.")
    parser.add_argument("--output-dir", default="output", help="Directory that contains *.out files.")
    parser.add_argument(
        "--vector-eps",
        type=float,
        default=1,
        help="Maximum allowed norm for answers that should be treated as zero vectors.",
    )
    parser.add_argument(
        "--gap-eps",
        type=float,
        default=5e-4,
        help="Maximum allowed residual gap after applying a non-zero MTV.",
    )
    parser.add_argument(
        "--area-eps",
        type=float,
        default=2 * 1e-5,
        help="Maximum allowed overlap area treated as numerical noise.",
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


def deduplicate_case_indices(indices: Sequence[int]) -> list[int]:
    ordered: list[int] = []
    seen: set[int] = set()
    for index in indices:
        if index <= 0:
            raise ValidationError(f"case index must be positive, got {index}")
        if index not in seen:
            seen.add(index)
            ordered.append(index)
    return ordered


def parse_inline_case_indices(tokens: Sequence[str]) -> list[int] | None:
    if not tokens:
        return None

    indices: list[int] = []
    for token in tokens:
        try:
            index = int(token)
        except ValueError:
            return None
        if index <= 0:
            raise ValidationError(f"case index must be positive, got {token}")
        indices.append(index)
    return deduplicate_case_indices(indices)


def datasets_from_targets(targets: Sequence[str], input_dir: Path, output_dir: Path) -> list[Dataset]:
    if targets:
        datasets: list[Dataset] = []
        for target in targets:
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


def discover_selection(args: argparse.Namespace) -> tuple[list[Dataset], list[int] | None, bool]:
    input_dir = Path(args.input_dir)
    output_dir = Path(args.output_dir)

    selected_cases: list[int] | None = None
    dataset_targets = list(args.targets)

    if args.cases:
        if len(dataset_targets) != 1:
            raise ValidationError("--cases requires exactly one dataset target")
        selected_cases = deduplicate_case_indices(args.cases)
    elif len(dataset_targets) >= 2:
        inline_cases = parse_inline_case_indices(dataset_targets[1:])
        if inline_cases is not None:
            selected_cases = inline_cases
            dataset_targets = dataset_targets[:1]

    datasets = datasets_from_targets(dataset_targets, input_dir, output_dir)
    visualize_selected_cases = selected_cases is not None
    if selected_cases is not None and len(datasets) != 1:
        raise ValidationError("case selection supports exactly one dataset")

    return datasets, selected_cases, visualize_selected_cases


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


def polygon_from_vertices(vertices: Sequence[Vec2]) -> Polygon:
    polygon = Polygon([(vertex.x, vertex.y) for vertex in vertices])
    if not polygon.is_valid:
        raise ValidationError("input polygon is invalid")
    return polygon


def measure_case(query: Vec2, answer: Vec2, polygon_a: Polygon, polygon_b: Polygon) -> CaseMetrics:
    moved_b = translate(polygon_b, xoff=query.x, yoff=query.y)
    final_b = translate(moved_b, xoff=answer.x, yoff=answer.y)
    return CaseMetrics(
        answer_norm=answer.norm(),
        initial_gap=polygon_a.distance(moved_b),
        initial_overlap_area=polygon_a.intersection(moved_b).area,
        initial_touches=polygon_a.touches(moved_b),
        final_gap=polygon_a.distance(final_b),
        final_overlap_area=polygon_a.intersection(final_b).area,
        final_touches=polygon_a.touches(final_b),
    )


def build_case_failure(
    case_index: int,
    query: Vec2,
    answer: Vec2,
    reason: str,
    metrics: CaseMetrics,
) -> CaseFailure:
    return CaseFailure(
        case_index=case_index,
        query=query,
        answer=answer,
        reason=reason,
        answer_norm=metrics.answer_norm,
        initial_gap=metrics.initial_gap,
        initial_overlap_area=metrics.initial_overlap_area,
        initial_touches=metrics.initial_touches,
        final_gap=metrics.final_gap,
        final_overlap_area=metrics.final_overlap_area,
        final_touches=metrics.final_touches,
    )


def evaluate_case(
    case_index: int,
    query: Vec2,
    answer: Vec2,
    polygon_a: Polygon,
    polygon_b: Polygon,
    tol: Tolerances,
) -> tuple[CaseMetrics, CaseFailure | None]:
    metrics = measure_case(query, answer, polygon_a, polygon_b)

    initially_clear = metrics.initial_overlap_area <= tol.area_eps
    if metrics.final_overlap_area > tol.area_eps:
        return metrics, build_case_failure(
            case_index,
            query,
            answer,
            "final polygons still overlap after applying solver output",
            metrics,
        )

    near_zero_eps = max(tol.vector_eps, tol.gap_eps)
    if initially_clear and metrics.answer_norm > near_zero_eps:
        return metrics, build_case_failure(
            case_index,
            query,
            answer,
            "expected near-zero vector for already separated/touching query",
            metrics,
        )

    if not initially_clear and not metrics.final_touches and metrics.final_gap > tol.gap_eps:
        return metrics, build_case_failure(
            case_index,
            query,
            answer,
            "final polygons are separated by a non-minimal residual gap",
            metrics,
        )

    return metrics, None


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent


def format_float(value: float) -> str:
    return f"{value:.10f}"


def format_case_footer(status: str, metrics: CaseMetrics) -> str:
    return (
        f"{status}; "
        f"initial_gap={metrics.initial_gap:.6g}, initial_overlap={metrics.initial_overlap_area:.6g}, "
        f"final_gap={metrics.final_gap:.6g}, final_overlap={metrics.final_overlap_area:.6g}"
    )


def save_case_figure(
    dataset: Dataset,
    case_index: int,
    answer: Vec2,
    figures_dir: Path,
    *,
    title_prefix: str,
    footer: str,
) -> Path | None:
    visualize_script = repo_root() / "tools" / "Visualize.py"
    output_path = figures_dir / f"{dataset.name}_case_{case_index:05d}.png"

    command = [
        sys.executable,
        str(visualize_script),
        "--input-file",
        str(dataset.input_path),
        "--case-index",
        str(case_index),
        "--answer",
        format_float(answer.x),
        format_float(answer.y),
        "--output",
        str(output_path),
        "--title-prefix",
        title_prefix,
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
            f"[WARN] failed to render figure for {dataset.name} case {case_index}: {stderr}",
            file=sys.stderr,
        )
        return None

    return output_path


def save_failure_figure(dataset: Dataset, failure: CaseFailure, figures_dir: Path) -> Path | None:
    footer = format_case_footer(failure.reason, CaseMetrics(
        answer_norm=failure.answer_norm,
        initial_gap=failure.initial_gap,
        initial_overlap_area=failure.initial_overlap_area,
        initial_touches=failure.initial_touches,
        final_gap=failure.final_gap,
        final_overlap_area=failure.final_overlap_area,
        final_touches=failure.final_touches,
    ))
    return save_case_figure(
        dataset,
        failure.case_index,
        failure.answer,
        figures_dir,
        title_prefix=f"{dataset.name} case {failure.case_index}",
        footer=footer,
    )


def validate_dataset(
    dataset: Dataset,
    tol: Tolerances,
    figures_dir: Path,
    fail_fast: bool,
    max_failure_figures_per_dataset: int,
    selected_cases: list[int] | None = None,
    visualize_selected_cases: bool = False,
) -> tuple[int, list[str], list[str]]:
    offline_input = read_offline_input(dataset.input_path)
    answers = read_answers(dataset.output_path, len(offline_input.queries))

    polygon_a = polygon_from_vertices(offline_input.polygon_a)
    polygon_b = polygon_from_vertices(offline_input.polygon_b)
    failure_messages: list[str] = []
    visualization_messages: list[str] = []
    saved_figure_count = 0

    if selected_cases is None:
        case_indices = list(range(1, len(offline_input.queries) + 1))
    else:
        invalid_cases = [case_index for case_index in selected_cases if case_index > len(offline_input.queries)]
        if invalid_cases:
            invalid_list = ", ".join(str(case_index) for case_index in invalid_cases)
            raise ValidationError(
                f"{dataset.name}: selected case index out of range [{1}, {len(offline_input.queries)}]: {invalid_list}"
            )
        case_indices = selected_cases

    for case_index in case_indices:
        query = offline_input.queries[case_index - 1]
        answer = answers[case_index - 1]
        metrics, failure = evaluate_case(case_index, query, answer, polygon_a, polygon_b, tol)

        selected_figure_path: Path | None = None
        if visualize_selected_cases:
            status = "PASS" if failure is None else f"FAIL: {failure.reason}"
            selected_figure_path = save_case_figure(
                dataset,
                case_index,
                answer,
                figures_dir,
                title_prefix=f"{dataset.name} case {case_index}",
                footer=format_case_footer(status, metrics),
            )
            if selected_figure_path is not None:
                visualization_messages.append(f"case {case_index}: {selected_figure_path}")

        if failure is None:
            continue

        figure_path = selected_figure_path
        if figure_path is None and saved_figure_count < max_failure_figures_per_dataset:
            figure_path = save_failure_figure(dataset, failure, figures_dir)
            if figure_path is not None:
                saved_figure_count += 1
        message = failure.message(tol)
        if figure_path is not None:
            message = f"{message}, figure={figure_path}"
        failure_messages.append(message)
        if fail_fast:
            break

    return len(case_indices), failure_messages, visualization_messages


def main() -> int:
    args = parse_args()
    tol = Tolerances(
        vector_eps=args.vector_eps,
        gap_eps=args.gap_eps,
        area_eps=args.area_eps,
    )
    figures_dir = Path(args.figures_dir)

    try:
        datasets, selected_cases, visualize_selected_cases = discover_selection(args)
    except ValidationError as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1
    if not datasets:
        print("No datasets found to validate.", file=sys.stderr)
        return 1

    checked_datasets = 0
    checked_cases = 0
    failed_datasets = 0

    for dataset in datasets:
        try:
            case_count, failure_messages, visualization_messages = validate_dataset(
                dataset,
                tol,
                figures_dir,
                args.fail_fast,
                args.max_failure_figures_per_dataset,
                selected_cases,
                visualize_selected_cases,
            )
        except ValidationError as exc:
            print(f"[FAIL] {dataset.name}: {exc}", file=sys.stderr)
            failed_datasets += 1
            if args.fail_fast:
                return 1
            continue

        if visualization_messages:
            for message in visualization_messages:
                print(f"[FIG] {dataset.name}: {message}")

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
