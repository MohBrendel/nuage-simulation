// Vecteurs de flottants : 16 a la fois en AVX-512, 8 en AVX2. Les operations + - * / sont natives.
#include <immintrin.h>
#if defined(__AVX512F__)
  #define W 16
  typedef __m512 V;
  #define lit(p)      _mm512_loadu_ps(p)
  #define ecrit(p,a)  _mm512_storeu_ps(p,a)
  #define tous(x)     _mm512_set1_ps(x)
  #define vmin        _mm512_min_ps
  #define vmax        _mm512_max_ps
  #define vabs        _mm512_abs_ps
  #define pos(c,a,b)  _mm512_mask_blend_ps(_mm512_cmp_ps_mask(c,_mm512_setzero_ps(),_CMP_GT_OQ),b,a)   // c>0 ? a : b
  #define rien(c)     (!_mm512_cmp_ps_mask(c,_mm512_setzero_ps(),_CMP_GT_OQ))                          // aucun c>0
  #define vmaxi       _mm512_reduce_max_ps
  static inline V signe(V a,V s){ __m512i m=_mm512_set1_epi32(1<<31);                                  // a avec le signe de s
    return _mm512_castsi512_ps(_mm512_or_si512(_mm512_castps_si512(a),_mm512_and_si512(_mm512_castps_si512(s),m))); }
  static inline V deux_puissance(V n){ return _mm512_scalef_ps(tous(1),n); }
  #define arrondi(a)  _mm512_roundscale_ps(a,0)
#elif defined(__AVX2__) && defined(__FMA__)
  #define W 8
  typedef __m256 V;
  #define lit(p)      _mm256_loadu_ps(p)
  #define ecrit(p,a)  _mm256_storeu_ps(p,a)
  #define tous(x)     _mm256_set1_ps(x)
  #define vmin        _mm256_min_ps
  #define vmax        _mm256_max_ps
  #define vabs(a)     _mm256_andnot_ps(_mm256_set1_ps(-0.f),a)
  #define pos(c,a,b)  _mm256_blendv_ps(b,a,_mm256_cmp_ps(c,_mm256_setzero_ps(),_CMP_GT_OQ))
  #define rien(c)     (!_mm256_movemask_ps(_mm256_cmp_ps(c,_mm256_setzero_ps(),_CMP_GT_OQ)))
  static inline float vmaxi(V a){ __m128 b=_mm_max_ps(_mm256_castps256_ps128(a),_mm256_extractf128_ps(a,1));
    b=_mm_max_ps(b,_mm_movehl_ps(b,b)); return _mm_cvtss_f32(_mm_max_ss(b,_mm_shuffle_ps(b,b,1))); }
  static inline V signe(V a,V s){ return _mm256_or_ps(a,_mm256_and_ps(s,_mm256_set1_ps(-0.f))); }
  static inline V deux_puissance(V n){ return _mm256_castsi256_ps(_mm256_slli_epi32(_mm256_add_epi32(_mm256_cvtps_epi32(n),_mm256_set1_epi32(127)),23)); }
  #define arrondi(a)  _mm256_round_ps(a,_MM_FROUND_TO_NEAREST_INT|_MM_FROUND_NO_EXC)
#else
  #error "Processeur sans AVX2 : il faut un Intel ou AMD de 2015 ou plus recent"
#endif

// Exponentielle, exacte a 2e-7 pres en relatif
static inline V vexp(V x){
  x=vmin(vmax(x,tous(-87)),tous(87)); V n=arrondi(x*tous(1.44269504f)), r=x-n*tous(.693359375f)+n*tous(2.12194440e-4f);
  V p=tous(1.9875691500e-4f);
  p=p*r+tous(1.3981999507e-3f); p=p*r+tous(8.3334519073e-3f); p=p*r+tous(4.1665795894e-2f); p=p*r+tous(1.6666665459e-1f);
  p=p*r+tous(5.0000001201e-1f); return (p*r*r+r+tous(1))*deux_puissance(n);
}
