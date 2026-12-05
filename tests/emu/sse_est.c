/* sse_est.c — the host CPU's SSE estimates, for tests/emu/l2.py (ctypes):
 * Unicorn computes rcp/rsqrt its own way (QEMU's exact value), the game
 * runs the CPU's estimate (docs/game/x87.md), and so does the lifted code
 * built with RECOMP_SSE_ESTIMATE_HOST. Level 2 gives the original the CPU's
 * estimate too, so the three agree. Built by tests/emu/Makefile. */
#include <xmmintrin.h>

void est_rsqrtps(const float *in, float *out) { _mm_storeu_ps(out, _mm_rsqrt_ps(_mm_loadu_ps(in))); }
void est_rcpps(const float *in, float *out) { _mm_storeu_ps(out, _mm_rcp_ps(_mm_loadu_ps(in))); }
/* scalar forms: lane 0 from the source, lanes 1-3 kept from the destination */
void est_rsqrtss(const float *dst, const float *in, float *out)
{
    _mm_storeu_ps(out, _mm_move_ss(_mm_loadu_ps(dst), _mm_rsqrt_ss(_mm_loadu_ps(in))));
}
void est_rcpss(const float *dst, const float *in, float *out)
{
    _mm_storeu_ps(out, _mm_move_ss(_mm_loadu_ps(dst), _mm_rcp_ss(_mm_loadu_ps(in))));
}
