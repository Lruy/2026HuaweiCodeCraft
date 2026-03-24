#!/usr/bin/env python3

from __future__ import annotations

import argparse
import sys
from dataclasses import dataclass
from pathlib import Path

if "--output" in sys.argv:
    import matplotlib

    matplotlib.use("Agg")

import matplotlib.pyplot as plt


@dataclass(frozen=True)
class OfflineInput:
    poly_a: list[tuple[float, float]]
    poly_b: list[tuple[float, float]]
    queries: list[tuple[float, float]]


def parse_numbers(line: str) -> list[float]:
    clean = line.replace(",", " ").strip()
    if not clean:
        return []
    return [float(x) for x in clean.split()]


def parse_polygon(line: str, vertex_count: int) -> list[tuple[float, float]]:
    nums = parse_numbers(line)
    expected = 2 * vertex_count
    if len(nums) != expected:
        raise ValueError(f"顶点坐标数量不正确，需要 {expected} 个数字，实际为 {len(nums)} 个。")

    return [(nums[i], nums[i + 1]) for i in range(0, len(nums), 2)]


def move_polygon(points: list[tuple[float, float]], vector: tuple[float, float]) -> list[tuple[float, float]]:
    dx, dy = vector
    return [(x + dx, y + dy) for x, y in points]


def close_polygon(points: list[tuple[float, float]]) -> tuple[list[float], list[float]]:
    if not points:
        return [], []
    xs = [p[0] for p in points] + [points[0][0]]
    ys = [p[1] for p in points] + [points[0][1]]
    return xs, ys


def polygon_center(points: list[tuple[float, float]]) -> tuple[float, float]:
    x_sum = sum(p[0] for p in points)
    y_sum = sum(p[1] for p in points)
    n = len(points)
    return x_sum / n, y_sum / n


def read_offline_input(path: Path) -> OfflineInput:
    raw_lines = [line.strip() for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if len(raw_lines) < 4:
        raise ValueError(f"{path}: 线下输入格式不完整。")

    counts = raw_lines[0].replace(",", " ").split()
    if len(counts) != 2:
        raise ValueError(f"{path}: 第一行应为两个整数。")

    n_a, n_b = int(counts[0]), int(counts[1])
    poly_a = parse_polygon(raw_lines[1], n_a)
    poly_b = parse_polygon(raw_lines[2], n_b)

    query_count = int(raw_lines[3])
    if len(raw_lines) < 4 + query_count:
        raise ValueError(f"{path}: query 数量不足，期望 {query_count} 个。")

    queries: list[tuple[float, float]] = []
    for idx in range(query_count):
        query = parse_numbers(raw_lines[4 + idx])
        if len(query) != 2:
            raise ValueError(f"{path}: 第 {idx + 1} 个 query 不是两个浮点数。")
        queries.append((query[0], query[1]))

    return OfflineInput(poly_a=poly_a, poly_b=poly_b, queries=queries)


def plot_polygon(
    ax: plt.Axes,
    points: list[tuple[float, float]],
    *,
    fill_color: str,
    edge_color: str,
    alpha: float,
    label: str | None,
    linestyle: str = "-",
    linewidth: float = 2.0,
) -> None:
    xs, ys = close_polygon(points)
    ax.fill(xs, ys, alpha=alpha, color=fill_color, label=label)
    ax.plot(xs, ys, color=edge_color, linestyle=linestyle, linewidth=linewidth)


def plot_scene(
    ax: plt.Axes,
    poly_a: list[tuple[float, float]],
    poly_b: list[tuple[float, float]],
    title: str,
    *,
    move_vector: tuple[float, float] | None = None,
    arrow_origin_poly: list[tuple[float, float]] | None = None,
    ghost_poly: list[tuple[float, float]] | None = None,
    footer: str | None = None,
) -> None:
    ax.set_title(title)
    ax.set_aspect("equal", adjustable="box")
    ax.grid(True, linestyle="--", alpha=0.35)

    plot_polygon(
        ax,
        poly_a,
        fill_color="#1f77b4",
        edge_color="#1f77b4",
        alpha=0.25,
        label="Polygon A",
    )

    if ghost_poly is not None:
        plot_polygon(
            ax,
            ghost_poly,
            fill_color="#7f7f7f",
            edge_color="#7f7f7f",
            alpha=0.10,
            label="Reference B",
            linestyle="--",
            linewidth=1.5,
        )

    plot_polygon(
        ax,
        poly_b,
        fill_color="#d62728",
        edge_color="#d62728",
        alpha=0.25,
        label="Polygon B",
    )

    if move_vector is not None:
        origin_poly = arrow_origin_poly if arrow_origin_poly is not None else poly_b
        cx, cy = polygon_center(origin_poly)
        dx, dy = move_vector
        ax.arrow(
            cx,
            cy,
            dx,
            dy,
            color="#2ca02c",
            width=0.01,
            head_width=0.12,
            length_includes_head=True,
            zorder=5,
        )

    if footer:
        ax.text(
            0.5,
            -0.14,
            footer,
            transform=ax.transAxes,
            ha="center",
            va="top",
            fontsize=9,
        )

    ax.legend(loc="best")


def create_failure_figure(
    poly_a: list[tuple[float, float]],
    poly_b: list[tuple[float, float]],
    query_vector: tuple[float, float],
    answer_vector: tuple[float, float],
    *,
    expected_vector: tuple[float, float] | None = None,
    title_prefix: str = "失败样例",
    footer: str | None = None,
) -> plt.Figure:
    moved_b = move_polygon(poly_b, query_vector)
    answered_b = move_polygon(moved_b, answer_vector)

    axes_count = 3 if expected_vector is not None else 2
    fig, axes = plt.subplots(1, axes_count, figsize=(7 * axes_count, 6))
    if axes_count == 1:
        axes = [axes]

    plot_scene(
        axes[0],
        poly_a,
        moved_b,
        f"{title_prefix}\nQuery 后的 B: ({query_vector[0]:.5f}, {query_vector[1]:.5f})",
        move_vector=query_vector,
        arrow_origin_poly=poly_b,
    )

    plot_scene(
        axes[1],
        poly_a,
        answered_b,
        f"应用选手输出: ({answer_vector[0]:.5f}, {answer_vector[1]:.5f})",
        move_vector=answer_vector,
        arrow_origin_poly=moved_b,
        ghost_poly=moved_b,
        footer=footer,
    )

    if expected_vector is not None:
        expected_b = move_polygon(moved_b, expected_vector)
        plot_scene(
            axes[2],
            poly_a,
            expected_b,
            f"最近精确 MTV: ({expected_vector[0]:.5f}, {expected_vector[1]:.5f})",
            move_vector=expected_vector,
            arrow_origin_poly=moved_b,
            ghost_poly=moved_b,
        )

    plt.tight_layout()
    return fig


def save_figure(fig: plt.Figure, output_path: Path) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(output_path, dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_more(ax: plt.Axes, poly_a: list[tuple[float, float]], poly_b: list[tuple[float, float]]) -> None:
    move_vec_1 = parse_numbers(input().strip())
    if len(move_vec_1) != 2:
        raise ValueError("移动向量应为两个浮点数：dx dy。")
    move_vec_1_tuple = (move_vec_1[0], move_vec_1[1])

    poly_b_m1 = move_polygon(poly_b, move_vec_1_tuple)
    ax.clear()
    plot_scene(
        ax,
        poly_a,
        poly_b_m1,
        f"B 平移 1: ({move_vec_1_tuple[0]:.2f}, {move_vec_1_tuple[1]:.2f})",
        move_vector=move_vec_1_tuple,
        arrow_origin_poly=poly_b,
    )
    plt.tight_layout()
    plt.draw()
    plt.pause(0.01)

    move_vec_2 = parse_numbers(input().strip())
    if len(move_vec_2) != 2:
        raise ValueError("移动向量应为两个浮点数：dx dy。")
    move_vec_2_tuple = (move_vec_2[0], move_vec_2[1])

    poly_b_m2 = move_polygon(poly_b_m1, move_vec_2_tuple)
    ax.clear()
    plot_scene(
        ax,
        poly_a,
        poly_b_m2,
        f"B 平移 2: ({move_vec_2_tuple[0]:.2f}, {move_vec_2_tuple[1]:.2f})",
        move_vector=move_vec_2_tuple,
        arrow_origin_poly=poly_b_m1,
        ghost_poly=poly_b_m1,
    )
    plt.tight_layout()
    plt.draw()
    plt.pause(0.01)


def interactive_main() -> int:
    first_line = input().strip()
    counts = first_line.replace(",", " ").split()
    if len(counts) != 2:
        raise ValueError("第一行应输入两个整数：多边形 A 与 B 的顶点数。")
    n_a, n_b = int(counts[0]), int(counts[1])
    if n_a < 3 or n_b < 3:
        raise ValueError("多边形顶点数必须 >= 3。")

    poly_a = parse_polygon(input().strip(), n_a)
    poly_b = parse_polygon(input().strip(), n_b)

    fig, ax = plt.subplots(1, 1, figsize=(7, 6))
    plot_scene(ax, poly_a, poly_b, "初始位置")
    plt.tight_layout()
    plt.show(block=False)
    plt.pause(0.01)

    while True:
        plot_more(ax, poly_a, poly_b)


def parse_cli_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Visualize polygon configurations.")
    parser.add_argument("--input-file", type=Path, help="Offline input file, e.g. data/practice_1.in")
    parser.add_argument("--case-index", type=int, help="1-based case index in the offline input file")
    parser.add_argument("--query", nargs=2, type=float, metavar=("DX", "DY"), help="Override query vector")
    parser.add_argument("--answer", nargs=2, type=float, metavar=("DX", "DY"), help="Solver output vector")
    parser.add_argument("--expected", nargs=2, type=float, metavar=("DX", "DY"), help="Nearest exact MTV")
    parser.add_argument("--output", type=Path, help="Save the figure to this file instead of interactive show")
    parser.add_argument("--title-prefix", default="失败样例", help="Figure title prefix")
    parser.add_argument("--footer", help="Extra text rendered below the answer subplot")
    return parser.parse_args()


def cli_main(args: argparse.Namespace) -> int:
    if args.input_file is None:
        return interactive_main()

    if args.answer is None:
        raise ValueError("使用 --input-file 时必须同时提供 --answer。")

    offline_input = read_offline_input(args.input_file)
    if args.query is not None:
        query_vector = (args.query[0], args.query[1])
    else:
        if args.case_index is None:
            raise ValueError("使用 --input-file 时必须提供 --case-index 或 --query。")
        if args.case_index <= 0 or args.case_index > len(offline_input.queries):
            raise ValueError(f"--case-index 超出范围，应在 [1, {len(offline_input.queries)}] 内。")
        query_vector = offline_input.queries[args.case_index - 1]

    answer_vector = (args.answer[0], args.answer[1])
    expected_vector = None if args.expected is None else (args.expected[0], args.expected[1])

    fig = create_failure_figure(
        offline_input.poly_a,
        offline_input.poly_b,
        query_vector,
        answer_vector,
        expected_vector=expected_vector,
        title_prefix=args.title_prefix,
        footer=args.footer,
    )

    if args.output is not None:
        save_figure(fig, args.output)
        return 0

    plt.show()
    return 0


def main() -> int:
    args = parse_cli_args()
    return cli_main(args)


if __name__ == "__main__":
    raise SystemExit(main())
