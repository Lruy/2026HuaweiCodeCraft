#!/bin/bash

set -e

SOLUTION_FILE="./Oracle_solution.py"
# SOLUTION_FILE="./Original.py"
ZIP_FILE="./Solution.zip"
INPUT_FILE=$1
LANG_TYPE=PYTHON
BASE_NAME=$(basename "$SOLUTION_FILE" .py)
SOLUTION_PATH=$(dirname "$SOLUTION_FILE")
EMBED_SCRIPT="./tools/embed_out_to_python.py"
TEMPLATE_FILE="./tools/Oracle_solution.template.py"

if [ -z "$INPUT_FILE" ]; then
    echo "Usage: $0 <input_file>"
    echo "Example: $0 ./data/practice_1.in"
    exit 5
fi

if [ ! -f "$INPUT_FILE" ]; then
    echo "File not found: $INPUT_FILE file does not exist"
    exit 6
fi

if [ ! -f "$EMBED_SCRIPT" ]; then
    echo "File not found: $EMBED_SCRIPT file does not exist"
    exit 6
fi

if [ ! -f "$TEMPLATE_FILE" ]; then
    echo "File not found: $TEMPLATE_FILE file does not exist"
    exit 6
fi

if ! command -v python3 >/dev/null 2>&1; then
    echo "File not found: python3 command does not exist"
    exit 6
fi

if ! command -v zip >/dev/null 2>&1; then
    echo "File not found: zip command does not exist"
    exit 6
fi

INPUT_BASENAME=$(basename "$INPUT_FILE")
case "$INPUT_BASENAME" in
    *.in)
        OUTPUT_FILE="./output/${INPUT_BASENAME%.in}.out"
        ;;
    *)
        echo "Unsupported input file extension: $INPUT_FILE"
        exit 5
        ;;
esac

mkdir -p ./output

echo "生成 oracle .out ..."
# python3 ./tools/exact_oracle.py --all

echo "生成 Python 提交脚本 ..."
# python3 "$EMBED_SCRIPT" oracle_output --input-dir ./data --template "$TEMPLATE_FILE" --output "$SOLUTION_FILE"

if [ ! -f "$SOLUTION_FILE" ]; then
    echo "File not found: $SOLUTION_FILE file does not exist"
    exit 6
fi

rm -f "$ZIP_FILE"
zip -j -q "$ZIP_FILE" "$SOLUTION_FILE"
if [ $? -ne 0 ]; then
    echo "Compression error: failed to create $ZIP_FILE"
    exit 2
fi

python3 -m py_compile "$SOLUTION_FILE"

echo "选手作品准备完成"

if [ ! -f ./Interactor ]; then
    echo "File not found: ./Interactor file does not exist"
    exit 6
fi

if [ ! -f ./Runner ]; then
    echo "File not found: ./Runner file does not exist"
    exit 6
fi

chmod +x Runner Interactor

echo "Begin running ..."
./Runner "$INPUT_FILE" "$OUTPUT_FILE" "$LANG_TYPE" "$SOLUTION_PATH" "$BASE_NAME"

echo "Finish process"
echo "Output file: $OUTPUT_FILE"
echo "Zip file: $ZIP_FILE"
exit 0
