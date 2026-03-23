import matplotlib.pyplot as plt


def parse_numbers(line):
	"""Parse a line that may contain spaces and commas into float numbers."""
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


def move_polygon(points, vector):
	dx, dy = vector
	return [(x + dx, y + dy) for x, y in points]


def close_polygon(points):
	if not points:
		return [], []
	xs = [p[0] for p in points] + [points[0][0]]
	ys = [p[1] for p in points] + [points[0][1]]
	return xs, ys


def polygon_center(points):
	x_sum = sum(p[0] for p in points)
	y_sum = sum(p[1] for p in points)
	n = len(points)
	return x_sum / n, y_sum / n


def plot_scene(ax, poly_a, poly_b, title, move_vector=None):
	ax.set_title(title)
	ax.set_aspect("equal", adjustable="box")
	ax.grid(True, linestyle="--", alpha=0.35)

	xa, ya = close_polygon(poly_a)
	xb, yb = close_polygon(poly_b)

	ax.fill(xa, ya, alpha=0.25, color="#1f77b4", label="Polygon A")
	ax.plot(xa, ya, color="#1f77b4", linewidth=2)

	ax.fill(xb, yb, alpha=0.25, color="#d62728", label="Polygon B")
	ax.plot(xb, yb, color="#d62728", linewidth=2)

	if move_vector is not None:
		cx, cy = polygon_center(poly_b)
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

	ax.legend(loc="best")

def plot_more(ax, poly_a, poly_b):
    move_vec_1 = parse_numbers(input().strip())
    if len(move_vec_1) != 2:
        raise ValueError("移动向量应为两个浮点数：dx dy。")
    move_vec_1 = (move_vec_1[0], move_vec_1[1])

    poly_b_m1 = move_polygon(poly_b, move_vec_1)
    ax.clear()
    plot_scene(
		ax,
		poly_a,
		poly_b_m1,
		f"B 平移 1: ({move_vec_1[0]:.2f}, {move_vec_1[1]:.2f})",
		move_vector=move_vec_1,
	)
    plt.tight_layout()
    plt.draw()
    plt.pause(0.01)

    move_vec_2 = parse_numbers(input().strip())
    if len(move_vec_2) != 2:
        raise ValueError("移动向量应为两个浮点数：dx dy。")
    move_vec_2 = (move_vec_2[0], move_vec_2[1])

    poly_b_m2 = move_polygon(poly_b_m1, move_vec_2)
    ax.clear()
    plot_scene(
		ax,
		poly_a,
		poly_b_m2,
		f"B 平移 2: ({move_vec_2[0]:.2f}, {move_vec_2[1]:.2f})",
		move_vector=move_vec_2,
	)
    plt.tight_layout()
    plt.draw()
    plt.pause(0.01)
 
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
    
    fig, ax = plt.subplots(1, 1, figsize=(7, 6))
    plot_scene(ax, poly_a, poly_b, "初始位置")
    plt.tight_layout()
    plt.show(block=False)
    plt.pause(0.01)
    while True:
        plot_more(ax, poly_a, poly_b)

if __name__ == "__main__":
	main()
    
