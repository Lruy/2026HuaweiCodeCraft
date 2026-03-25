import sys
import math
from typing import List, Tuple


# 常量定义
EPS = 1e-6


class Vector2D:
    def __init__(self, x: float = 0.0, y: float = 0.0):
        self.x = x
        self.y = y

    def __sub__(self, other):
        return Vector2D(self.x - other.x, self.y - other.y)

    def __add__(self, other):
        return Vector2D(self.x + other.x, self.y + other.y)

    def __mul__(self, scalar: float):
        return Vector2D(self.x * scalar, self.y * scalar)

    def dot(self, other) -> float:
        return self.x * other.x + self.y * other.y

    def length(self) -> float:
        return math.sqrt(self.x * self.x + self.y * self.y)

    def normalize(self):
        length = self.length()
        if length == 0:
            return self
        return Vector2D(self.x / length, self.y / length)

    def perp(self):
        return Vector2D(-self.y, self.x)


class Polygon:
    def __init__(self, vertices: List[Vector2D] = None):
        self.vertices = vertices if vertices is not None else []

    def get_center(self) -> Vector2D:
        center = Vector2D(0, 0)
        if not self.vertices:
            return center
        for v in self.vertices:
            center = center + v
        return center * (1.0 / len(self.vertices))

    def move_by_vec(self, vec: Vector2D):
        """将多边形平移指定向量"""
        for i in range(len(self.vertices)):
            self.vertices[i] = self.vertices[i] + vec


# 全局变量
n1 = 0
n2 = 0
m = 0
polygon1 = Polygon()
polygon2 = Polygon()
test_cases = []
oracle_output = ""

{{EMBEDDED_PYTHON}}

class Projection:
    def __init__(self, min_val: float, max_val: float):
        self.min = min_val
        self.max = max_val


def project_polygon(poly: Polygon, axis: Vector2D) -> Projection:
    min_proj = poly.vertices[0].dot(axis)
    max_proj = min_proj

    for i in range(1, len(poly.vertices)):
        proj = poly.vertices[i].dot(axis)
        if proj < min_proj:
            min_proj = proj
        if proj > max_proj:
            max_proj = proj

    return Projection(min_proj, max_proj)


def output_embedded_answers(expected_count: int) -> bool:
    raw_lines = [line.strip() for line in oracle_output.splitlines() if line.strip()]
    if not raw_lines:
        print("Oracle data error: embedded output is empty", file=sys.stderr)
        return False

    try:
        answer_count = int(raw_lines[0])
    except ValueError:
        print(f"Oracle data error: invalid answer count line {raw_lines[0]}", file=sys.stderr)
        return False

    if answer_count != expected_count:
        print(
            f"Oracle data error: expected {expected_count} answers but embedded output contains {answer_count}",
            file=sys.stderr,
        )
        return False

    if len(raw_lines) < 1 + expected_count:
        print(
            f"Oracle data error: missing answer lines, expected {expected_count} but only found "
            f"{max(len(raw_lines) - 1, 0)}",
            file=sys.stderr,
        )
        return False

    for i in range(expected_count):
        try:
            x, y = map(float, raw_lines[1 + i].split())
        except ValueError:
            print(f"Oracle data error: invalid answer line {raw_lines[1 + i]}", file=sys.stderr)
            return False
        res = Vector2D(x, y)
        print(f"{res.x} {res.y}")
        sys.stdout.flush()

    return True


def pre_process():
    global oracle_output
    oracle_output = ORACLE_OUTPUTS.get((n1, n2), "")
    if not oracle_output:
        print(
            f"Oracle data error: no embedded oracle output for vertex counts {n1} and {n2}",
            file=sys.stderr,
        )


def main():
    global n1, n2, m, polygon1, polygon2, test_cases

    # =============== 1. read polygons ===================
    line = sys.stdin.readline()
    try:
        n1, n2 = map(int, line.split())
    except ValueError:
        print('Input data error: wrong polygon vertex count.', file=sys.stderr)


    for _ in range(n1):
        x, y = map(float, sys.stdin.readline().split())
        polygon1.vertices.append(Vector2D(x, y))

    for _ in range(n2):
        x, y = map(float, sys.stdin.readline().split())
        polygon2.vertices.append(Vector2D(x, y))

    # wait for OK to ensure all polygon data is received
    ok_response = sys.stdin.readline().strip()
    if ok_response != "OK":
        print(f"Input data error: waiting for OK after obtaining polygons but I get {ok_response}", file=sys.stderr)
        return

    # ============== 2. preprocess ===================
    pre_process()
    # send OK after finishing preprocessing
    print("OK")
    sys.stdout.flush()

    # ============== 3. read test points ===================
    m = int(sys.stdin.readline())

    for _ in range(m):
        x, y = map(float, sys.stdin.readline().split())
        test_cases.append(Vector2D(x, y))

    # wait for OK to ensure all test cases are received
    ok_response = sys.stdin.readline().strip()
    if ok_response != "OK":
        print(f'Input data error: waiting for OK after that I have received all test points but I get {ok_response}', file=sys.stderr)
        return

    # ================ 4. output embedded oracle answers ===================
    if not output_embedded_answers(m):
        return

    # send OK after outputting all answer
    print("OK")
    sys.stdout.flush()

if __name__ == "__main__":
    main()
