# 开发与运行说明

## 依赖

本项目使用 `quom` 生成单文件代码。首次使用前请先安装：

```bash
pip install quom
```

## 构建

日常开发只需要修改 `src/` 目录下的代码。

在 VS Code 中按 `Ctrl+Shift+B` 执行默认 `Build` 任务后，会自动完成配置和构建，并在 `build/` 目录生成以下产物：

```bash
./build/Solution
./build/Solution.cpp
./build/DebugRunner
```

其中：

1. `Solution` 是本地调试用可执行文件。
2. `Solution.cpp` 是由 `quom` 拼接出的单文件版本。
3. `DebugRunner` 是调试阶段用于生成交互输入的辅助程序。

如果需要在命令行手动构建，也可以执行：

```bash
cmake -S . -B build
cmake --build build
```

## 调试

构建完成后，打开 VS Code 的调试页面，在调试配置中选择对应的数据集，例如：

```text
Debug Solution practice_1
Debug Solution practice_2
...
Debug Solution practice_7
```

不同调试项对应不同的 `data/practice_*.in` 输入数据，你可以在调试页面直接切换想要使用的测试数据。

启动调试时，VS Code 会自动：

1. 调用 `DebugRunner` 生成调试输入。
2. 启动 `build/Solution` 进行交互式调试。
3. 将调试输出写入 `build/practice_*.solution.out`。

## 运行与提交

在需要按官方单文件方式运行时，执行：

```bash
bash run_and_test.sh ./data/practice_1.in
```

脚本只需要传入一个 `input_file`，例如 `./data/practice_1.in`。运行时会自动：

1. 使用 `./build/Solution.cpp` 作为唯一提交源码。
2. 按官方要求编译并运行这个单文件版本。
3. 将结果输出到 `./output/` 目录，输出文件名与输入文件名一致，仅把 `.in` 改为 `.out`。
4. 在项目根目录生成或更新 `./Solution.zip`，压缩包内包含 `Solution.cpp`，可直接用于提交。

例如：

```bash
./data/practice_1.in -> ./output/practice_1.out
```

如果你刚修改过 `src/` 代码，建议先按一次 `Ctrl+Shift+B`，确保 `build/Solution.cpp` 和相关构建产物已经更新。
