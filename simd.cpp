#include "raster.h"

#include <immintrin.h>

// Compile this file once per instruction set. main.cpp stays at the default ISA.
#ifdef __AVX512F__

static void vector_span(const Span& s, int count, float* depth, std::uint32_t* color) {
    const auto lanes = _mm512_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
    for (int x = 0; x < count; x += 16) {
        auto offsets = _mm512_add_epi32(lanes, _mm512_set1_epi32(x));
        auto edge = [&](int i) {
            return _mm512_add_epi32(_mm512_set1_epi32(s.value[i]),
                                    _mm512_mullo_epi32(offsets, _mm512_set1_epi32(s.step[i])));
        };

        auto e0 = edge(0), e1 = edge(1), e2 = edge(2);
        auto mask = _mm512_cmplt_epi32_mask(offsets, _mm512_set1_epi32(count));
        mask &= _mm512_cmpge_epi32_mask(e0, _mm512_set1_epi32(s.threshold[0]));
        mask &= _mm512_cmpge_epi32_mask(e1, _mm512_set1_epi32(s.threshold[1]));
        mask &= _mm512_cmpge_epi32_mask(e2, _mm512_set1_epi32(s.threshold[2]));
        if (!mask) continue;

        auto z1 = _mm512_mul_ps(_mm512_cvtepi32_ps(e1), _mm512_set1_ps(s.dz1));
        auto z2 = _mm512_mul_ps(_mm512_cvtepi32_ps(e2), _mm512_set1_ps(s.dz2));
        auto z = _mm512_add_ps(_mm512_add_ps(_mm512_set1_ps(s.depth), z1), z2);
        auto previous = _mm512_maskz_loadu_ps(mask, depth + x);
        mask = _mm512_mask_cmp_ps_mask(mask, z, previous, _CMP_LT_OQ);
        _mm512_mask_storeu_ps(depth + x, mask, z);
        _mm512_mask_storeu_epi32(color + x, mask, _mm512_set1_epi32(s.color));
    }
}

void triangle_avx512(Frame& frame, Vertex a, Vertex b, Vertex c, std::uint32_t color) {
    draw_triangle<vector_span>(frame, a, b, c, color);
}

#elif defined(__AVX2__)

static void vector_span(const Span& s, int count, float* depth, std::uint32_t* color) {
    const auto lanes = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
    for (int x = 0; x < count; x += 8) {
        auto offsets = _mm256_add_epi32(lanes, _mm256_set1_epi32(x));
        auto edge = [&](int i) {
            return _mm256_add_epi32(_mm256_set1_epi32(s.value[i]),
                                    _mm256_mullo_epi32(offsets, _mm256_set1_epi32(s.step[i])));
        };

        auto e0 = edge(0), e1 = edge(1), e2 = edge(2);
        auto mask = _mm256_cmpgt_epi32(_mm256_set1_epi32(count), offsets);
        mask = _mm256_and_si256(mask, _mm256_cmpgt_epi32(e0, _mm256_set1_epi32(s.threshold[0] - 1)));
        mask = _mm256_and_si256(mask, _mm256_cmpgt_epi32(e1, _mm256_set1_epi32(s.threshold[1] - 1)));
        mask = _mm256_and_si256(mask, _mm256_cmpgt_epi32(e2, _mm256_set1_epi32(s.threshold[2] - 1)));
        if (_mm256_testz_si256(mask, mask)) continue;

        auto z1 = _mm256_mul_ps(_mm256_cvtepi32_ps(e1), _mm256_set1_ps(s.dz1));
        auto z2 = _mm256_mul_ps(_mm256_cvtepi32_ps(e2), _mm256_set1_ps(s.dz2));
        auto z = _mm256_add_ps(_mm256_add_ps(_mm256_set1_ps(s.depth), z1), z2);
        auto previous = _mm256_maskload_ps(depth + x, mask);
        auto closer = _mm256_cmp_ps(z, previous, _CMP_LT_OQ);
        mask = _mm256_and_si256(mask, _mm256_castps_si256(closer));
        _mm256_maskstore_ps(depth + x, mask, z);
        _mm256_maskstore_epi32(reinterpret_cast<int*>(color + x), mask, _mm256_set1_epi32(s.color));
    }
}

void triangle_avx2(Frame& frame, Vertex a, Vertex b, Vertex c, std::uint32_t color) {
    draw_triangle<vector_span>(frame, a, b, c, color);
}

#else
#error Compile simd.cpp with either -mavx2 or -mavx512f.
#endif
