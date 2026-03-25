#!/usr/bin/env python3

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from oracle_common import (
    DEFAULT_CONTAINS_EPS,
    DEFAULT_DEDUP_EPS,
    ValidationError,
    load_dataset_input,
    load_oracle_answers,
    nearly_equal_vecs,
    oracle_answers,
    parse_polygon_line,
    parse_vec,
)


class ProtocolError(RuntimeError):
    pass


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Replay exact oracle answers through the official text protocol for local validation only."
        ),
        epilog=(
            "Examples: oracle_protocol.py practice_1 | "
            "oracle_protocol.py data/practice_1.in | "
            "oracle_protocol.py oracle_output/practice_1.out"
        ),
    )
    parser.add_argument(
        "target",
        nargs="?",
        help="Dataset name, .in path, or precomputed .out path.",
    )
    parser.add_argument("--dataset", dest="legacy_dataset", help=argparse.SUPPRESS)
    parser.add_argument("--oracle-file", dest="legacy_oracle_file", help=argparse.SUPPRESS)
    parser.add_argument("--input-dir", default="data", help="Directory that contains *.in files.")
    parser.add_argument("--output-dir", default="oracle_output", help="Directory that contains generated *.out files.")
    parser.add_argument(
        "--contains-eps",
        type=float,
        default=DEFAULT_CONTAINS_EPS,
        help="Boundary-contact epsilon used when computing answers on the fly.",
    )
    parser.add_argument(
        "--exact-eps",
        type=float,
        default=DEFAULT_DEDUP_EPS,
        help="Deduplication epsilon used when computing answers on the fly.",
    )
    args = parser.parse_args()

    provided_targets = [value for value in (args.target, args.legacy_dataset, args.legacy_oracle_file) if value]
    if len(provided_targets) != 1:
        parser.error("provide exactly one target: dataset name, .in path, or .out path")

    args.target = provided_targets[0]
    return args


def read_required_line(stream, label: str) -> str:
    line = stream.readline()
    if line == "":
        raise ProtocolError(f"unexpected EOF while reading {label}")
    return line.strip()


def expect_protocol_input(stream, expected_input) -> None:
    header_line = read_required_line(stream, "polygon vertex counts")
    header_tokens = header_line.split()
    if len(header_tokens) != 2:
        raise ProtocolError(f"invalid polygon vertex count line: {header_line}")

    polygon_a_count = int(header_tokens[0])
    polygon_b_count = int(header_tokens[1])
    if polygon_a_count != len(expected_input.polygon_a) or polygon_b_count != len(expected_input.polygon_b):
        raise ProtocolError(
            "polygon vertex counts do not match the expected dataset: "
            f"got {polygon_a_count} {polygon_b_count}"
        )

    polygon_a_line = read_required_line(stream, "polygon A coordinates")
    polygon_b_line = read_required_line(stream, "polygon B coordinates")
    actual_polygon_a = parse_polygon_line(polygon_a_line, polygon_a_count, "stdin polygon A")
    actual_polygon_b = parse_polygon_line(polygon_b_line, polygon_b_count, "stdin polygon B")
    if not nearly_equal_vecs(actual_polygon_a, expected_input.polygon_a):
        raise ProtocolError("polygon A does not match the expected dataset")
    if not nearly_equal_vecs(actual_polygon_b, expected_input.polygon_b):
        raise ProtocolError("polygon B does not match the expected dataset")

    ok_line = read_required_line(stream, "polygon stage OK")
    if ok_line != "OK":
        raise ProtocolError(f"expected polygon stage OK, got: {ok_line}")


def expect_queries(stream, expected_queries) -> None:
    query_count_line = read_required_line(stream, "query count")
    query_count = int(query_count_line)
    if query_count != len(expected_queries):
        raise ProtocolError(f"query count does not match the expected dataset: got {query_count}")

    actual_queries = [
        parse_vec(read_required_line(stream, f"query {idx + 1}").split(), f"stdin query {idx + 1}")
        for idx in range(query_count)
    ]
    if not nearly_equal_vecs(actual_queries, expected_queries):
        raise ProtocolError("query list does not match the expected dataset")

    ok_line = read_required_line(stream, "final input OK")
    if ok_line != "OK":
        raise ProtocolError(f"expected final input OK, got: {ok_line}")


def emit_answers(answers) -> None:
    for answer in answers:
        print(f"{answer.x:.5f} {answer.y:.5f}", flush=True)
    print("OK", flush=True)


def main() -> int:
    args = parse_args()
    input_dir = Path(args.input_dir)
    output_dir = Path(args.output_dir)

    try:
        target_path = Path(args.target)
        if target_path.suffix == ".out":
            _, expected_input, answers = load_oracle_answers(target_path, input_dir, output_dir)
        else:
            _, expected_input = load_dataset_input(args.target, input_dir, output_dir)
            answers = None

        expect_protocol_input(sys.stdin, expected_input)

        if answers is None:
            answers = oracle_answers(
                expected_input,
                contains_eps=args.contains_eps,
                exact_eps=args.exact_eps,
            )

        print("OK", flush=True)
        expect_queries(sys.stdin, expected_input.queries)
        emit_answers(answers)
    except (ProtocolError, ValidationError, ValueError) as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
