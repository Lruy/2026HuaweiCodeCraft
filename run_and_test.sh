#!/bin/bash

SOLUTION_FILE="./build/Solution.cpp"
ZIP_FILE="./Solution.zip"
INPUT_FILE=$1
LANG_TYPE=CPP
BASE_NAME=$(basename "$SOLUTION_FILE" .cpp)
SOLUTION_PATH=$(dirname "$SOLUTION_FILE")

if [ -z "$INPUT_FILE" ]; then
    echo "Usage: $0 <input_file>"
    echo "Example: $0 ./data/practice_1.in"
    exit 5
fi

if [ ! -f "$INPUT_FILE" ]; then
    echo "File not found: $INPUT_FILE file does not exist"
    exit 6
fi

if [ ! -f "$SOLUTION_FILE" ]; then
    echo "File not found: $SOLUTION_FILE file does not exist"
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

zip -j -q "$ZIP_FILE" "$SOLUTION_FILE"
if [ $? -ne 0 ]; then
    echo "Compression error: failed to create $ZIP_FILE"
    exit 2
fi

g++ -std=c++11 "$SOLUTION_FILE" -o "$SOLUTION_PATH/$BASE_NAME" -O2 -lpthread
if [ $? -ne 0 ]; then
    echo "Compilation error: $SOLUTION_FILE compilation failed"
    exit 2
fi
if [ ! -f "$SOLUTION_PATH/$BASE_NAME" ]; then
    echo "File not found: $SOLUTION_PATH/$BASE_NAME file does not exist"
    exit 6
fi

echo "选手作品编译完成"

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
