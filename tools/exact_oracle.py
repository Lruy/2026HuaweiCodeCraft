#!/usr/bin/env python3

from __future__ import annotations

import argparse
from pathlib import Path

from oracle_common import (
    DEFAULT_CONTAINS_EPS,
    DEFAULT_DEDUP_EPS,
    DatasetSpec,
    ValidationError,
    dataset_from_target,
    load_dataset_input,
    oracle_answers,
    write_answers,
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Generate exact MTV answers for Huawei contest offline datasets. "
            "Outputs match the DebugRunner .out format: count, answers, runtime."
        ),
        epilog=(
            "Examples: exact_oracle.py practice_1 | "
            "exact_oracle.py data/practice_1.in --output /tmp/practice_1.out | "
            "exact_oracle.py --all"
        ),
    )
    parser.add_argument(
        "targets",
        nargs="*",
        help="Dataset names or .in paths. If omitted, --all is implied.",
    )
    parser.add_argument("--all", action="store_true", help="Generate outputs for every practice_*.in dataset.")
    parser.add_argument("--input", help="Explicit input file path for single-dataset generation.")
    parser.add_argument("--output", help="Explicit output file path for single-dataset generation.")
    parser.add_argument("--input-dir", default="data", help="Directory that contains *.in files.")
    parser.add_argument("--output-dir", default="oracle_output", help="Directory used for generated *.out files.")
    parser.add_argument(
        "--contains-eps",
        type=float,
        default=DEFAULT_CONTAINS_EPS,
        help="Boundary-contact epsilon used when classifying zero MTV cases.",
    )
    parser.add_argument(
        "--exact-eps",
        type=float,
        default=DEFAULT_DEDUP_EPS,
        help="Deduplication epsilon used when enumerating equally optimal MTVs.",
    )
    return parser.parse_args()


def resolve_datasets(args: argparse.Namespace) -> list[DatasetSpec]:
    input_dir = Path(args.input_dir)
    output_dir = Path(args.output_dir)

    if args.input:
        if args.targets or args.all:
            raise ValidationError("--input cannot be combined with positional targets or --all")
        input_path = Path(args.input)
        output_path = Path(args.output) if args.output else output_dir / f"{input_path.stem}.out"
        return [DatasetSpec(input_path.stem, input_path, output_path)]

    if args.output:
        if args.all or len(args.targets) != 1:
            raise ValidationError("--output requires exactly one dataset target or --input")
        dataset = dataset_from_target(args.targets[0], input_dir, output_dir)
        return [DatasetSpec(dataset.name, dataset.input_path, Path(args.output))]

    if args.all or not args.targets:
        return [
            DatasetSpec(input_path.stem, input_path, output_dir / f"{input_path.stem}.out")
            for input_path in sorted(input_dir.glob("practice_*.in"))
        ]

    return [dataset_from_target(target, input_dir, output_dir) for target in args.targets]


def main() -> int:
    args = parse_args()
    input_dir = Path(args.input_dir)
    output_dir = Path(args.output_dir)

    try:
        datasets = resolve_datasets(args)
        if not datasets:
            raise ValidationError("no datasets found")

        for dataset in datasets:
            _, offline_input = load_dataset_input(str(dataset.input_path), input_dir=input_dir, output_dir=output_dir)
            answers = oracle_answers(
                offline_input,
                contains_eps=args.contains_eps,
                exact_eps=args.exact_eps,
            )
            write_answers(dataset.output_path, answers, elapsed_nanoseconds=0)
            print(f"[OK] {dataset.name}: wrote {dataset.output_path} ({len(answers)} answers)")
    except ValidationError as exc:
        print(f"[FAIL] {exc}")
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
