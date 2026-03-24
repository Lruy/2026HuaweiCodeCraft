cmake_minimum_required(VERSION 3.10)
project(QuomAmalgamation)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 1. 在系统中查找 quom 命令
find_program(QUOM_EXECUTABLE NAMES quom)
if(NOT QUOM_EXECUTABLE)
    message(FATAL_ERROR "找不到 quom！请先在命令行运行 'pip install quom'")
endif()

# 2. 收集 src/ 下的所有源码和头文件
file(GLOB_RECURSE PROJECT_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
file(GLOB_RECURSE PROJECT_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)
set(ALL_SRC_FILES ${PROJECT_SOURCES} ${PROJECT_HEADERS})

# 3. 指定输入的主入口文件，和输出的单文件路径
set(MAIN_ENTRY_CPP "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
set(COMBINED_CPP "${CMAKE_CURRENT_BINARY_DIR}/Solution.cpp")

# CMake 自带 clean 目标；将自定义生成文件显式加入清理列表。
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES "${COMBINED_CPP}")

# 4. 定义自定义命令，调用 quom
add_custom_command(
    OUTPUT ${COMBINED_CPP}
    # 执行命令: quom src/main.cpp build/Solution.cpp -I src
    # (-I 代表 include 目录，防止头文件找不到)
    COMMAND ${QUOM_EXECUTABLE} ${MAIN_ENTRY_CPP} ${COMBINED_CPP} -I ${CMAKE_CURRENT_SOURCE_DIR}/src
    DEPENDS ${ALL_SRC_FILES}
    COMMENT "正在使用 quom 拼接代码到 Solution.cpp..."
    VERBATIM
)

# 5. 生成一个虚拟目标（可选），方便如果你只想拼接代码而不想编译，可以运行 make generate_single_file
add_custom_target(generate_single_file DEPENDS ${COMBINED_CPP})

# 6. 使用新拼接出的单文件创建可执行程序
add_executable(Solution ${PROJECT_SOURCES})
add_dependencies(Solution generate_single_file)
target_include_directories(Solution PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(DebugRunner "${CMAKE_CURRENT_SOURCE_DIR}/tools/debug_runner.cpp")
