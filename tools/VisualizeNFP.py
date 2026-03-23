import matplotlib.pyplot as plt

try:
	import pyclipper
except ImportError as exc:
	raise ImportError(
		"缺少依赖 pyclipper，请先安装: pip install pyclipper"
	) from exc


SCALE = 100000


def parse_numbers(line):
	clean = line.replace(",", " ").strip()
	if not clean:
		return []
	return [float(x) for x in clean.split()]


def parse_polygon(line, vertex_count):
	nums = parse_numbers(line)
	expected = 2 * vertex_count
	if len(nums) != expected:
		raise ValueError(
			f"顶点坐标数量不正确，需要 {expected} 个数字，实际为 {len(nums)} 个。"
		)

	points = []
	for i in range(0, len(nums), 2):
		points.append((nums[i], nums[i + 1]))
	return points


def signed_area(points):
	area2 = 0.0
	n = len(points)
	for i in range(n):
		x1, y1 = points[i]
		x2, y2 = points[(i + 1) % n]
		area2 += x1 * y2 - x2 * y1
	return area2 / 2.0


def ensure_ccw(points):
	if signed_area(points) < 0:
		return list(reversed(points))
	return points


def to_int_path(points):
	return [
		(int(round(x * SCALE)), int(round(y * SCALE)))
		for x, y in points
	]


def to_float_path(path):
	return [
		(x / SCALE, y / SCALE)
		for x, y in path
	]


def close_polygon(points):
	if not points:
		return [], []
	xs = [p[0] for p in points] + [points[0][0]]
	ys = [p[1] for p in points] + [points[0][1]]
	return xs, ys


def compute_minkowski_diff(poly_a, poly_b):
	"""计算闵可夫斯基差 A ⊖ B = A ⊕ (-B)"""
	poly_a = ensure_ccw(poly_a)
	poly_b = ensure_ccw(poly_b)

	# 对 B 的所有点取反
	neg_b = [(-x, -y) for x, y in poly_b]

	a_path = to_int_path(poly_a)
	b_path = to_int_path(neg_b)

	raw_diff = pyclipper.MinkowskiSum(b_path, a_path, True)
	if not raw_diff:
		return []

	pc = pyclipper.Pyclipper()
	pc.AddPaths(raw_diff, pyclipper.PT_SUBJECT, True)
	merged = pc.Execute(
		pyclipper.CT_UNION,
		pyclipper.PFT_NONZERO,
		pyclipper.PFT_NONZERO,
	)

	return [to_float_path(path) for path in merged if len(path) >= 3]


def plot_scene(poly_a, poly_b, diff_polys):
	fig, ax = plt.subplots(1, 1, figsize=(8, 7))
	ax.set_title("Polygon A / Polygon B / Minkowski Difference (A ⊖ B)")
	ax.set_aspect("equal", adjustable="box")
	ax.grid(True, linestyle="--", alpha=0.35)

	xa, ya = close_polygon(poly_a)
	xb, yb = close_polygon(poly_b)
	ax.fill(xa, ya, alpha=0.25, color="#1f77b4", label="Polygon A")
	ax.plot(xa, ya, color="#1f77b4", linewidth=2)
	ax.fill(xb, yb, alpha=0.25, color="#d62728", label="Polygon B")
	ax.plot(xb, yb, color="#d62728", linewidth=2)

	for i, diff in enumerate(diff_polys):
		xn, yn = close_polygon(diff)
		label = "A ⊖ B" if i == 0 else None
		ax.fill(xn, yn, alpha=0.18, color="#2ca02c", label=label)
		ax.plot(xn, yn, color="#2ca02c", linewidth=2)

	ax.legend(loc="best")
	plt.tight_layout()
	plt.show()


def main():
	first_line = input().strip()
	counts = first_line.replace(",", " ").split()
	if len(counts) != 2:
		raise ValueError("第一行应输入两个整数：多边形 A 与 B 的顶点数。")

	n_a, n_b = int(counts[0]), int(counts[1])
	if n_a < 3 or n_b < 3:
		raise ValueError("多边形顶点数必须 >= 3。")

	poly_a = parse_polygon(input().strip(), n_a)
	poly_b = parse_polygon(input().strip(), n_b)

	diff_polys = compute_minkowski_diff(poly_a, poly_b)
	if not diff_polys:
		raise ValueError("闵可夫斯基差计算失败：请检查输入多边形是否为有效简单多边形。")

	plot_scene(poly_a, poly_b, diff_polys)


if __name__ == "__main__":
	main()
