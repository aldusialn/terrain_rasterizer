# Terrain rasterizer

A C++20 project that turns an elevation grid into a triangle mesh and
renders it on the CPU. It uses an orthographic camera, a depth buffer, and
flat shading. It writes a 1280 × 720 BMP.

![USGS Grand Canyon elevation data rendered at full grid resolution](docs/canyon.png)

## Run it

On x86-64 Windows with MinGW g++ in PATH, run this in PowerShell:

```powershell
.\build.ps1
.\build\terrain.exe --backend all --output terrain.bmp
```

The first run uses a generated terrain grid. Try `--grid 2049` for 8.4 million
triangles or `--view close` to zoom in. `--help` lists the options.

The scalar loop tests one pixel at a time. AVX2 and AVX-512 test 8 and 16
adjacent pixels, respectively. The vector loops use masks for edge coverage,
the end of the row, and the depth test. By default the executable picks the
widest supported backend. Use `--backend all` to time each available backend
and check that its color and depth buffers match the scalar reference.

## Grand Canyon benchmark

Windows 11, Core i7-13700H, MinGW g++ 16.2.0, `-O3`, one thread. All times are
medians of 21 frames after one warm-up. Raster time includes triangle setup
and drawing. Frame time also includes projection and clearing the buffers.
Heightmap loading, terrain shading, and image writing are outside both times.

| Grid and view | Triangles | Scalar raster / frame | AVX2 raster / frame | Raster speedup |
| --- | ---: | ---: | ---: | ---: |
| 2049 × 2049, overview | 8,388,608 | 145.28 / 163.75 ms | 159.40 / 177.83 ms | 0.91× |
| 2049 × 2049, close | 8,388,608 | 158.81 / 177.59 ms | 176.37 / 194.91 ms | 0.90× |
| 65 × 65, close | 8,192 | 7.04 / 7.32 ms | 2.77 / 2.97 ms | 2.54× |

Both buffers matched in all three runs. The coarse grid gives each triangle
more pixels across a row, so the AVX2 loop can use more of its lanes. On the
full grid, most triangles have short spans and the vector setup costs can
outweigh the savings.

The same camera view at two grid resolutions:

| 65 × 65 grid · 8,192 triangles | 2049 × 2049 grid · 8,388,608 triangles |
| :---: | :---: |
| ![Coarse mesh showing large facets on the canyon walls](docs/canyon-coarse.png) | ![Full-resolution mesh showing ridges and gullies on the same canyon walls](docs/canyon-close.png) |
