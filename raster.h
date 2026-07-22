#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

struct Frame {
    int width, height;
    std::vector<float> depth;
    std::vector<std::uint32_t> color;

    Frame(int w, int h) : width(w), height(h), depth(w * h), color(w * h) {}
};

// Screen coordinates are snapped to 1/8 of a pixel.
struct Vertex {
    int x, y;
    float depth;
};

struct Edge {
    int a, b, c, threshold;

    Edge(Vertex p, Vertex q)
        : a(p.y - q.y), b(q.x - p.x), c(p.x * q.y - p.y * q.x),
          threshold(a > 0 || (a == 0 && b > 0) ? 0 : 1) {}

    int at(int x, int y) const { return a * x + b * y + c; }
};

struct Span {
    int value[3], step[3], threshold[3];
    float depth, dz1, dz2;
    std::uint32_t color;
};

inline void scalar_span(const Span& s, int count, float* depth, std::uint32_t* color) {
    int e0 = s.value[0], e1 = s.value[1], e2 = s.value[2];
    for (int x = 0; x < count; ++x) {
        if (e0 >= s.threshold[0] && e1 >= s.threshold[1] && e2 >= s.threshold[2]) {
            float z = (s.depth + e1 * s.dz1) + e2 * s.dz2;
            if (z < depth[x]) {
                depth[x] = z;
                color[x] = s.color;
            }
        }
        e0 += s.step[0];
        e1 += s.step[1];
        e2 += s.step[2];
    }
}

template <auto draw_span>
void draw_triangle(Frame& frame, Vertex a, Vertex b, Vertex c, std::uint32_t color) {
    int area = Edge(a, b).at(c.x, c.y);
    if (area == 0) return;
    if (area < 0) {
        std::swap(b, c);
        area = -area;
    }

    int left = std::max(0, std::min({a.x, b.x, c.x}) / 8);
    int right = std::min(frame.width - 1, std::max({a.x, b.x, c.x}) / 8);
    int top = std::max(0, std::min({a.y, b.y, c.y}) / 8);
    int bottom = std::min(frame.height - 1, std::max({a.y, b.y, c.y}) / 8);
    if (left > right || top > bottom) return;

    Edge edges[] = {Edge(b, c), Edge(c, a), Edge(a, b)};
    Span span{};
    span.color = color;
    span.depth = a.depth;
    span.dz1 = (b.depth - a.depth) / area;
    span.dz2 = (c.depth - a.depth) / area;
    for (int i = 0; i < 3; ++i) {
        span.value[i] = edges[i].at(left * 8 + 4, top * 8 + 4);
        span.step[i] = edges[i].a * 8;
        span.threshold[i] = edges[i].threshold;
    }
    for (int y = top; y <= bottom; ++y) {
        int start = y * frame.width + left;
        draw_span(span, right - left + 1, frame.depth.data() + start, frame.color.data() + start);
        for (int i = 0; i < 3; ++i) span.value[i] += edges[i].b * 8;
    }
}

using DrawTriangle = void (*)(Frame&, Vertex, Vertex, Vertex, std::uint32_t);

void triangle_avx2(Frame&, Vertex, Vertex, Vertex, std::uint32_t);
void triangle_avx512(Frame&, Vertex, Vertex, Vertex, std::uint32_t);
