# 选手运行demo命令

## 使用 CMake 构建

以下命令都可以直接在项目根目录运行。

### 依赖

本项目依赖 `quom` 生成单文件代码；若未安装，可先执行：

```bash
pip install quom
```

### 配置构建目录

```bash
cmake -S . -B build
```

### 编译可执行文件

```bash
cmake --build build
```

编译完成后，可执行文件位于：

```bash
./build/Solution
```

### 仅生成单文件

```bash
cmake --build build --target generate_single_file
```

生成结果位于：

```bash
./build/combined.cpp
```

### 清理构建产物

```bash
cmake --build build --target clean
```

## 命令格式
```bash
bash run_and_test.sh <solution_file> <input_file> <output_file>
```
其中:
1. solution_file：示例程序，位于demos目录下，有c、c++、java和python四种语言  
2. input_file: 用例数据, 位于data目录下，有多组测试用例，命名格式为：practice_*.in  
3. output_file: 示例程序输出结果文件


## 执行如下命令可运行此demo程序
```
bash run_and_test.sh ./demos/Solution.cpp ./data/practice_1.in ./data/practice_1.out
```
