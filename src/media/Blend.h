#pragma once
#include <emmintrin.h>
#include <cstdint>

// Fixed-point weights use 256 as unity. The bias includes rounding.
inline void blendRow(uint8_t* out,const uint8_t* left,const uint8_t* right,int width,
                     int ka,int kb,int bias) {
    const auto zero = _mm_setzero_si128();
    const auto mix = [=](__m128i x, __m128i y) {
        auto ax = _mm_mullo_epi16(x, _mm_set1_epi16(ka));
        auto by = _mm_mullo_epi16(y, _mm_set1_epi16(kb));
        return _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(ax,by),_mm_set1_epi16(bias)),8);
    };
    int i=0;
    for (;i+16<=width;i+=16) {
        auto x=_mm_loadu_si128(reinterpret_cast<const __m128i*>(left+i));
        auto z=_mm_loadu_si128(reinterpret_cast<const __m128i*>(right+i));
        auto lo=mix(_mm_unpacklo_epi8(x,zero),_mm_unpacklo_epi8(z,zero));
        auto hi=mix(_mm_unpackhi_epi8(x,zero),_mm_unpackhi_epi8(z,zero));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out+i),_mm_packus_epi16(lo,hi));
    }
    for (;i<width;++i) out[i]=(ka*left[i]+kb*right[i]+bias)>>8;
}
