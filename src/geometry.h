#pragma once

#include <cmath>
#include <initializer_list>
#include <vector>

struct Vector2D {
    double x;
    double y;

    Vector2D(double x_value = 0.0, double y_value = 0.0) : x(x_value), y(y_value) {}

    Vector2D operator-(const Vector2D& other) const { return Vector2D(x - other.x, y - other.y); }
    Vector2D operator+(const Vector2D& other) const { return Vector2D(x + other.x, y + other.y); }
    Vector2D operator*(double scalar) const { return Vector2D(x * scalar, y * scalar); }

    double Dot(const Vector2D& other) const { return x * other.x + y * other.y; }
    double Length() const { return std::sqrt(x * x + y * y); }

    Vector2D Normalize() const
    {
        const double len = Length();
        if (len == 0.0) {
            return *this;
        }
        return Vector2D(x / len, y / len);
    }

    // Perpendicular vector 与当前向量垂直，方向为逆时针
    Vector2D Perp() const { return Vector2D(-y, x); }
};

struct Polygon {
    std::vector<Vector2D> vertices;

    Polygon() = default;
    // initializer_list 作用是可以直接用花括号初始化 Polygon，例如 Polygon poly = {{0, 0}, {1, 0}, {0, 1}};
    Polygon(std::initializer_list<Vector2D> vertices_value) : vertices(vertices_value) {}

    // 计算多边形的中心点，作为启发式方法的一部分
    Vector2D GetCenter() const
    {
        Vector2D center(0.0, 0.0);
        if (vertices.empty()) {
            return center;
        }

        for (const auto& vertex : vertices) {
            center = center + vertex;
        }
        return center * (1.0 / vertices.size());
    }

    void MoveByVec(const Vector2D& vec)
    {
        for (auto& vertex : vertices) {
            vertex = vertex + vec;
        }
    }
};
