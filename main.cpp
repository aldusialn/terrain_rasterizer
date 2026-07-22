#include "raster.h"

#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

struct Terrain {
    int width, height;
    std::vector<float> elevation;
    std::vector<std::uint32_t> color;

    Terrain(int w, int h) : width(w), height(h), elevation(w * h) {}
};

int number(const std::string& text, int low, int high) {
    std::size_t end;
    int n = std::stoi(text, &end);
    if (end != text.size() || n < low || n > high)
        throw std::runtime_error("number out of range: " + text);
    return n;
}

Terrain load_pgm(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("could not open " + path);
    auto token = [&] {
        in >> std::ws;
        while (in.peek() == '#') {
            in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            in >> std::ws;
        }
        std::string word;
        in >> word;
        return word;
    };

    if (token() != "P5") throw std::runtime_error("expected a binary PGM (P5)");
    int width = number(token(), 2, 4096);
    int height = number(token(), 2, 4096);
    int max_value = number(token(), 1, 65535);
    int separator = in.get();
    if (!std::isspace(separator)) throw std::runtime_error("invalid PGM header");
    if (separator == '\r' && in.peek() == '\n') in.get();

    Terrain terrain(width, height);
    for (float& h : terrain.elevation) {
        int value = in.get();
        if (max_value > 255 && value != EOF) {
            int low = in.get();
            value = low == EOF ? EOF : value * 256 + low;
        }
        if (value < 0 || value > max_value) throw std::runtime_error("invalid PGM pixel data");
        h = static_cast<float>(value) / max_value;
    }
    return terrain;
}

Terrain make_terrain(int size) {
    Terrain terrain(size, size);
    for (int row = 0; row < size; ++row) {
        float y = 2.0f * row / (size - 1) - 1.0f;
        for (int col = 0; col < size; ++col) {
            float x = 2.0f * col / (size - 1) - 1.0f;
            float river = 0.23f * std::sin(4.0f * y) + 0.07f * std::sin(10.0f * y);
            float distance = std::abs(x - river);
            float valley = 1.0f - std::exp(-4.0f * distance * distance);
            float ridges = 0.10f * std::sin(15.0f * y + 7.0f * x)
                         + 0.06f * std::sin(32.0f * x - 18.0f * y)
                         + 0.024f * std::sin(80.0f * x + 66.0f * y);
            terrain.elevation[row * size + col] =
                std::clamp(0.12f + (0.73f + ridges) * valley, 0.0f, 1.0f);
        }
    }
    return terrain;
}

constexpr float height_scale = 0.44f;

void shade_terrain(Terrain& terrain) {
    constexpr float palette[][3] = {
        {37, 94, 105}, {111, 111, 71}, {173, 128, 85}, {205, 161, 119}, {244, 220, 179}
    };
    int w = terrain.width, h = terrain.height;
    terrain.color.resize((w - 1) * (h - 1));
    float spacing = 2.0f / (std::max(w, h) - 1);
    for (int y = 0; y < h - 1; ++y) {
        for (int x = 0; x < w - 1; ++x) {
            int i = y * w + x;
            float a = terrain.elevation[i];
            float b = terrain.elevation[i + 1];
            float c = terrain.elevation[i + w];
            float d = terrain.elevation[i + w + 1];
            float dx = ((b + d) - (a + c)) * height_scale / (2 * spacing);
            float dy = ((c + d) - (a + b)) * height_scale / (2 * spacing);
            float diffuse = (0.40f * dx + 0.84f - 0.36f * dy) /
                            std::sqrt(dx * dx + 1 + dy * dy);
            float light = 0.38f + 0.68f * std::max(0.0f, diffuse);

            float level = a + b + c + d;
            int band = std::min(3, static_cast<int>(level));
            std::uint32_t color = 0;
            for (int channel = 0; channel < 3; ++channel) {
                float value = std::lerp(palette[band][channel], palette[band + 1][channel], level - band);
                color = (color << 8) | static_cast<std::uint32_t>(std::min(255.0f, value * light));
            }
            terrain.color[y * (w - 1) + x] = color;
        }
    }
}

void project(const Terrain& terrain, bool close, const Frame& frame, std::vector<Vertex>& points) {
    float yaw = close ? 0.38f : 0.55f;
    float pitch = close ? 0.53f : 0.62f;
    float cy = std::cos(yaw), sy = std::sin(yaw);
    float cp = std::cos(pitch), sp = std::sin(pitch);
    float zoom = frame.height * (close ? 1.13f : 0.365f);
    float spacing = 2.0f / (std::max(terrain.width, terrain.height) - 1);

    for (int y = 0; y < terrain.height; ++y) {
        for (int x = 0; x < terrain.width; ++x) {
            int i = y * terrain.width + x;
            float u = (x - (terrain.width - 1) * 0.5f) * spacing;
            float v = (y - (terrain.height - 1) * 0.5f) * spacing;
            float h = (terrain.elevation[i] - 0.5f) * height_scale;
            float across = cy * u - sy * v;
            float forward = sy * u + cy * v;
            float sx = frame.width * 0.5f + zoom * across;
            float sy_screen = frame.height * 0.5f - zoom * (cp * h - sp * forward);
            points[i] = {static_cast<int>(std::round(sx * 8)), static_cast<int>(std::round(sy_screen * 8)),
                         -(cp * forward + sp * h)};
        }
    }
}

void draw_terrain(Frame& frame, const Terrain& terrain, const std::vector<Vertex>& points,
                  DrawTriangle triangle) {
    int w = terrain.width;
    for (int y = 0; y < terrain.height - 1; ++y) {
        for (int x = 0; x < w - 1; ++x) {
            int i = y * w + x;
            auto color = terrain.color[y * (w - 1) + x];
            triangle(frame, points[i], points[i + 1], points[i + w], color);
            triangle(frame, points[i + 1], points[i + w + 1], points[i + w], color);
        }
    }
}

void save_bmp(const Frame& frame, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    auto write = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) {
            out.put(static_cast<char>(value & 255));
            value >>= 8;
        }
    };

    int bytes = frame.width * frame.height * 4;
    out.write("BM", 2);
    write(54 + bytes, 4);
    write(0, 4);
    write(54, 4);
    write(40, 4);
    write(frame.width, 4);
    write(-frame.height, 4); // Store rows from top to bottom.
    write(1, 2);
    write(32, 2);
    write(0, 4);
    write(bytes, 4);
    for (int i = 0; i < 4; ++i) write(0, 4);

    std::vector<unsigned char> pixels(bytes);
    for (std::size_t i = 0; i < frame.color.size(); ++i) {
        std::uint32_t c = frame.color[i];
        pixels[i * 4] = c & 255;
        pixels[i * 4 + 1] = (c >> 8) & 255;
        pixels[i * 4 + 2] = (c >> 16) & 255;
    }
    out.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    out.close();
    if (!out) throw std::runtime_error("could not write " + path);
}

double median(std::vector<double>& times) {
    std::sort(times.begin(), times.end());
    auto n = times.size();
    return (times[(n - 1) / 2] + times[n / 2]) / 2;
}

struct Backend {
    std::string name;
    DrawTriangle draw;
    bool available;
};

double benchmark(const Terrain& terrain, bool close, int frames, Frame& frame,
                 const Backend& backend, double scalar_ms) {
    std::vector<Vertex> points(terrain.elevation.size());
    std::vector<double> raster_times, frame_times;
    using Clock = std::chrono::steady_clock;
    for (int i = 0; i <= frames; ++i) {
        auto start = Clock::now();
        std::fill(frame.depth.begin(), frame.depth.end(), std::numeric_limits<float>::infinity());
        std::fill(frame.color.begin(), frame.color.end(), 0x19242d);
        project(terrain, close, frame, points);
        auto raster_start = Clock::now();
        draw_terrain(frame, terrain, points, backend.draw);
        auto end = Clock::now();
        if (i > 0) {
            raster_times.push_back(std::chrono::duration<double, std::milli>(end - raster_start).count());
            frame_times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
        }
    }
    double raster_ms = median(raster_times);
    std::cout << std::fixed << std::setprecision(2) << backend.name << ": " << raster_ms
              << " ms raster, " << median(frame_times) << " ms frame";
    if (scalar_ms > 0) std::cout << " (" << scalar_ms / raster_ms << "x scalar raster speed)";
    std::cout << '\n';
    return raster_ms;
}

int main(int argc, char** argv) try {
    int grid = 513, frames = 5;
    bool close = false;
    std::string heightmap, output = "terrain.bmp", mode = "auto";
    for (int i = 1; i < argc; ++i) {
        std::string key = argv[i];
        if (key == "--help") {
            std::cout << "terrain [--grid N | --heightmap FILE.pgm] [--view overview|close]\n"
                         "        [--frames N] [--output FILE.bmp] [--backend auto|all|scalar|avx2|avx512]\n";
            return 0;
        }
        if (i + 1 == argc) throw std::runtime_error("missing value for " + key);
        std::string value = argv[++i];
        if (key == "--grid") grid = number(value, 2, 4096);
        else if (key == "--frames") frames = number(value, 1, 1000);
        else if (key == "--heightmap") heightmap = value;
        else if (key == "--output") output = value;
        else if (key == "--backend") mode = value;
        else if (key == "--view" && (value == "overview" || value == "close")) close = value == "close";
        else throw std::runtime_error("unknown option or value: " + key + " " + value);
    }

    // The compiler's CPU check also accounts for OS support for saving vector registers.
    const Backend backends[] = {
        {"scalar", draw_triangle<scalar_span>, true},
        {"avx2", triangle_avx2, __builtin_cpu_supports("avx2") != 0},
        {"avx512", triangle_avx512, __builtin_cpu_supports("avx512f") != 0 &&
                                   __builtin_cpu_supports("avx2") != 0}
    };
    const Backend* selected = nullptr;
    for (const auto& backend : backends) {
        if (mode == "auto" && backend.available) selected = &backend;
        if (mode == backend.name) {
            if (!backend.available) throw std::runtime_error(mode + " is unavailable on this CPU/OS");
            selected = &backend;
        }
    }
    if (!selected && mode != "all") throw std::runtime_error("unknown backend: " + mode);

    Terrain terrain = heightmap.empty() ? make_terrain(grid) : load_pgm(heightmap);
    shade_terrain(terrain);
    Frame frame(1280, 720);
    std::cout << terrain.width << 'x' << terrain.height << " grid, "
              << 2 * (terrain.width - 1) * (terrain.height - 1) << " triangles, "
              << (close ? "close" : "overview") << " view, " << frames << " timed frames\n";
    if (selected) {
        benchmark(terrain, close, frames, frame, *selected, 0);
    } else {
        double scalar_ms = benchmark(terrain, close, frames, frame, backends[0], 0);
        Frame simd_frame(frame.width, frame.height);
        for (int i = 1; i < 3; ++i) {
            const auto& backend = backends[i];
            if (!backend.available) {
                std::cout << backend.name << ": unavailable on this CPU/OS\n";
                continue;
            }
            benchmark(terrain, close, frames, simd_frame, backend, scalar_ms);
            if (simd_frame.color != frame.color || simd_frame.depth != frame.depth)
                throw std::runtime_error(backend.name + " output differs from scalar");
            std::cout << backend.name << " color and depth match scalar\n";
        }
    }
    save_bmp(frame, output);
    std::cout << output << '\n';
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
