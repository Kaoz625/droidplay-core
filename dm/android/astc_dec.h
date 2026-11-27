// astc_dec.h - a small ASTC LDR block decoder (2D blocks, every size 4x4..12x12) to 8-bit RGBA.
// Written for droidplay-core (blz/astc-cpu, 27 Nov 2026) from the Khronos Data Format Specification's ASTC chapter; MIT, as the rest of this repository.
// Checked block for block against ARM astcenc 5.2.0 (Apache-2.0, used only as the reference in a test, not included) on random and encoder-made blocks.
// Output follows the decode-to-unorm8 rules: endpoints widened to 16 bits ((c << 8) | c, or | 0x80 for sRGB), interpolated, top 8 bits kept.
// Void-extent blocks give their colour; illegal blocks and HDR endpoint modes (an LDR format) give the error colour, magenta (255, 0, 255, 255).
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t bits, trits, quints; } astcd_ise;
static const astcd_ise ASTCD_ISE[21] = {{1,0,0},{0,1,0},{2,0,0},{0,0,1},{1,1,0},{3,0,0},{1,0,1},{2,1,0},{4,0,0},{2,0,1},{3,1,0},
                                        {5,0,0},{3,0,1},{4,1,0},{6,0,0},{4,0,1},{5,1,0},{7,0,0},{5,0,1},{6,1,0},{8,0,0}};
static int astcd_ise_bits(int n, int q) {
    const astcd_ise *e = &ASTCD_ISE[q];
    return n * e->bits + (e->trits ? (8 * n + 4) / 5 : e->quints ? (7 * n + 2) / 3 : 0);
}
static inline uint32_t astcd_gb(const uint64_t *b, int pos, int n, int lim) {   // bits [pos, pos+n) of the 128; bits at lim and past read 0
    if (n <= 0 || pos >= lim) return 0;
    if (pos + n > lim) n = lim - pos;
    uint64_t v;
    if (pos >= 64) v = b[1] >> (pos - 64);
    else if (pos == 0) v = b[0];
    else v = (b[0] >> pos) | (b[1] << (64 - pos));
    return (uint32_t)(v & ((1ull << n) - 1));
}
#define ASTCD_B(x, i) (((x) >> (i)) & 1u)
static void astcd_trits(uint32_t T, uint8_t t[5]) {
    uint32_t C;
    if (((T >> 2) & 7) == 7) { C = (((T >> 5) & 7) << 2) | (T & 3); t[4] = 2; t[3] = 2; }
    else { C = T & 0x1F; if (((T >> 5) & 3) == 3) { t[4] = 2; t[3] = (uint8_t)ASTCD_B(T, 7); } else { t[4] = (uint8_t)ASTCD_B(T, 7); t[3] = (uint8_t)((T >> 5) & 3); } }
    if ((C & 3) == 3) { t[2] = 2; t[1] = (uint8_t)ASTCD_B(C, 4); t[0] = (uint8_t)((ASTCD_B(C, 3) << 1) | (ASTCD_B(C, 2) & !ASTCD_B(C, 3))); }
    else if (((C >> 2) & 3) == 3) { t[2] = 2; t[1] = 2; t[0] = (uint8_t)(C & 3); }
    else { t[2] = (uint8_t)ASTCD_B(C, 4); t[1] = (uint8_t)((C >> 2) & 3); t[0] = (uint8_t)((ASTCD_B(C, 1) << 1) | (ASTCD_B(C, 0) & !ASTCD_B(C, 1))); }
}
static void astcd_quints(uint32_t Q, uint8_t q[3]) {
    if (((Q >> 1) & 3) == 3 && ((Q >> 5) & 3) == 0) {
        q[2] = (uint8_t)((ASTCD_B(Q, 0) << 2) | ((ASTCD_B(Q, 4) & !ASTCD_B(Q, 0)) << 1) | (ASTCD_B(Q, 3) & !ASTCD_B(Q, 0))); q[1] = 4; q[0] = 4;
    } else {
        uint32_t C;
        if (((Q >> 1) & 3) == 3) { q[2] = 4; C = (((Q >> 3) & 3) << 3) | ((~(Q >> 5) & 3) << 1) | (Q & 1); }
        else { q[2] = (uint8_t)((Q >> 5) & 3); C = Q & 0x1F; }
        if ((C & 7) == 5) { q[1] = 4; q[0] = (uint8_t)((C >> 3) & 3); } else { q[1] = (uint8_t)((C >> 3) & 3); q[0] = (uint8_t)(C & 7); }
    }
}
// n values of quantization q from bit pos (bits at lim and past read 0): their low bits and their trit / quint
static void astcd_ise_decode(const uint64_t *b, int pos, int lim, int n, int q, uint8_t *lo, uint8_t *tq) {
    int m = ASTCD_ISE[q].bits;
    if (ASTCD_ISE[q].trits) {
        for (int i = 0; i < n; i += 5) {
            uint32_t v[5], T = 0; uint8_t t[5];
            v[0] = astcd_gb(b, pos, m, lim); pos += m; T |= astcd_gb(b, pos, 2, lim); pos += 2;
            v[1] = astcd_gb(b, pos, m, lim); pos += m; T |= astcd_gb(b, pos, 2, lim) << 2; pos += 2;
            v[2] = astcd_gb(b, pos, m, lim); pos += m; T |= astcd_gb(b, pos, 1, lim) << 4; pos += 1;
            v[3] = astcd_gb(b, pos, m, lim); pos += m; T |= astcd_gb(b, pos, 2, lim) << 5; pos += 2;
            v[4] = astcd_gb(b, pos, m, lim); pos += m; T |= astcd_gb(b, pos, 1, lim) << 7; pos += 1;
            astcd_trits(T, t);
            for (int k = 0; k < 5 && i + k < n; k++) { lo[i + k] = (uint8_t)v[k]; tq[i + k] = t[k]; }
        }
    } else if (ASTCD_ISE[q].quints) {
        for (int i = 0; i < n; i += 3) {
            uint32_t v[3], Q = 0; uint8_t t[3];
            v[0] = astcd_gb(b, pos, m, lim); pos += m; Q |= astcd_gb(b, pos, 3, lim); pos += 3;
            v[1] = astcd_gb(b, pos, m, lim); pos += m; Q |= astcd_gb(b, pos, 2, lim) << 3; pos += 2;
            v[2] = astcd_gb(b, pos, m, lim); pos += m; Q |= astcd_gb(b, pos, 2, lim) << 5; pos += 2;
            astcd_quints(Q, t);
            for (int k = 0; k < 3 && i + k < n; k++) { lo[i + k] = (uint8_t)v[k]; tq[i + k] = t[k]; }
        }
    } else for (int i = 0; i < n; i++) { lo[i] = (uint8_t)astcd_gb(b, pos, m, lim); tq[i] = 0; pos += m; }
}
static uint32_t astcd_rep(uint32_t v, int m, int to) {   // m bits replicated to fill `to` bits
    uint32_t r = 0; int s = to;
    while (s > 0) { s -= m; r |= s >= 0 ? v << s : v >> -s; }
    return r & ((1u << to) - 1);
}
static uint8_t astcd_unq_color(int q, uint32_t v, uint32_t d) {
    int m = ASTCD_ISE[q].bits;
    if (!ASTCD_ISE[q].trits && !ASTCD_ISE[q].quints) return (uint8_t)astcd_rep(v, m, 8);
    uint32_t A = (v & 1) ? 0x1FF : 0, B = 0, C = 0, b = ASTCD_B(v, 1), c = ASTCD_B(v, 2), dd = ASTCD_B(v, 3), e = ASTCD_B(v, 4), f = ASTCD_B(v, 5);
    if (ASTCD_ISE[q].trits) switch (m) {
        case 1: C = 204; break;
        case 2: C = 93; B = b << 8 | b << 4 | b << 2 | b << 1; break;
        case 3: C = 44; B = c << 8 | b << 7 | c << 3 | b << 2 | c << 1 | b; break;
        case 4: C = 22; B = dd << 8 | c << 7 | b << 6 | dd << 2 | c << 1 | b; break;
        case 5: C = 11; B = e << 8 | dd << 7 | c << 6 | b << 5 | e << 1 | dd; break;
        case 6: C = 5; B = f << 8 | e << 7 | dd << 6 | c << 5 | b << 4 | f; break;
    } else switch (m) {
        case 1: C = 113; break;
        case 2: C = 54; B = b << 8 | b << 3 | b << 2; break;
        case 3: C = 26; B = c << 8 | b << 7 | c << 2 | b << 1 | c; break;
        case 4: C = 13; B = dd << 8 | c << 7 | b << 6 | dd << 1 | c; break;
        case 5: C = 6; B = e << 8 | dd << 7 | c << 6 | b << 5 | e; break;
    }
    uint32_t T = d * C + B; T ^= A; return (uint8_t)((A & 0x80) | (T >> 2));
}
static uint8_t astcd_unq_weight(int q, uint32_t v, uint32_t d) {
    int m = ASTCD_ISE[q].bits;
    if (q == 1) return (uint8_t)(d * 32);   // range 3: 0, 32, 64
    if (q == 3) return (uint8_t)(d * 16);   // range 5: 0, 16, 32, 48, 64
    if (!ASTCD_ISE[q].trits && !ASTCD_ISE[q].quints) { uint32_t r = astcd_rep(v, m, 6); return (uint8_t)(r > 32 ? r + 1 : r); }
    uint32_t A = (v & 1) ? 0x7F : 0, B = 0, C = 0, b = ASTCD_B(v, 1), c = ASTCD_B(v, 2);
    if (ASTCD_ISE[q].trits) { if (m == 1) C = 50; else if (m == 2) { C = 23; B = b << 6 | b << 2 | b; } else { C = 11; B = c << 6 | b << 5 | c << 1 | b; } }
    else { if (m == 1) C = 28; else { C = 13; B = b << 6 | b << 1; } }
    uint32_t T = d * C + B; T ^= A; T = (A & 0x20) | (T >> 2);
    return (uint8_t)(T > 32 ? T + 1 : T);
}
static uint32_t astcd_hash52(uint32_t p) {
    p ^= p >> 15; p -= p << 17; p += p << 7; p += p << 4; p ^= p >> 5; p += p << 16; p ^= p >> 7; p ^= p >> 3; p ^= p << 6; p ^= p >> 17; return p;
}
static int astcd_partition(int seed, int x, int y, int z, int count, int small) {
    if (small) { x <<= 1; y <<= 1; z <<= 1; }
    seed += (count - 1) * 1024;
    uint32_t r = astcd_hash52((uint32_t)seed);
    uint32_t s1 = r & 0xF, s2 = (r >> 4) & 0xF, s3 = (r >> 8) & 0xF, s4 = (r >> 12) & 0xF, s5 = (r >> 16) & 0xF, s6 = (r >> 20) & 0xF, s7 = (r >> 24) & 0xF,
             s8 = (r >> 28) & 0xF, s9 = (r >> 18) & 0xF, s10 = (r >> 22) & 0xF, s11 = (r >> 26) & 0xF, s12 = ((r >> 30) | (r << 2)) & 0xF;
    s1 *= s1; s2 *= s2; s3 *= s3; s4 *= s4; s5 *= s5; s6 *= s6; s7 *= s7; s8 *= s8; s9 *= s9; s10 *= s10; s11 *= s11; s12 *= s12;
    int sh1, sh2;
    if (seed & 1) { sh1 = (seed & 2) ? 4 : 5; sh2 = count == 3 ? 6 : 5; } else { sh1 = count == 3 ? 6 : 5; sh2 = (seed & 2) ? 4 : 5; }
    int sh3 = (seed & 0x10) ? sh1 : sh2;
    s1 >>= sh1; s2 >>= sh2; s3 >>= sh1; s4 >>= sh2; s5 >>= sh1; s6 >>= sh2; s7 >>= sh1; s8 >>= sh2; s9 >>= sh3; s10 >>= sh3; s11 >>= sh3; s12 >>= sh3;
    int a = (int)(s1 * x + s2 * y + s11 * z + (r >> 14)), b = (int)(s3 * x + s4 * y + s12 * z + (r >> 10)),
        c = (int)(s5 * x + s6 * y + s9 * z + (r >> 6)), d = (int)(s7 * x + s8 * y + s10 * z + (r >> 2));
    a &= 0x3F; b &= 0x3F; c &= 0x3F; d &= 0x3F;
    if (count < 4) d = 0;
    if (count < 3) c = 0;
    if (a >= b && a >= c && a >= d) return 0;
    if (b >= c && b >= d) return 1;
    if (c >= d) return 2;
    return 3;
}
static int astcd_block_mode(uint32_t m, int *xw, int *yw, int *dual, int *wq) {
    int base = (m >> 4) & 1, H = (m >> 9) & 1, D = (m >> 10) & 1, A = (m >> 5) & 3;
    if (m & 3) {
        base |= (m & 3) << 1; int B = (m >> 7) & 3;
        switch ((m >> 2) & 3) {
            case 0: *xw = B + 4; *yw = A + 2; break;
            case 1: *xw = B + 8; *yw = A + 2; break;
            case 2: *xw = A + 2; *yw = B + 8; break;
            default: B &= 1; if (m & 0x100) { *xw = B + 2; *yw = A + 2; } else { *xw = A + 2; *yw = B + 6; } break;
        }
    } else {
        base |= ((m >> 2) & 3) << 1; if (((m >> 2) & 3) == 0) return 0;
        int B = (m >> 9) & 3;
        switch ((m >> 7) & 3) {
            case 0: *xw = 12; *yw = A + 2; break;
            case 1: *xw = A + 2; *yw = 12; break;
            case 2: *xw = A + 6; *yw = B + 6; D = 0; H = 0; break;
            default: switch ((m >> 5) & 3) { case 0: *xw = 6; *yw = 10; break; case 1: *xw = 10; *yw = 6; break; default: return 0; } break;
        }
    }
    *dual = D; *wq = (base - 2) + 6 * H;
    return 1;
}
static inline int astcd_clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void astcd_bts(int *a, int *b) { *b >>= 1; *b |= *a & 0x80; *a >>= 1; *a &= 0x3F; if (*a & 0x20) *a -= 0x40; }   // bit_transfer_signed(a, b)
// one partition's endpoints from its values; 0: an HDR mode (the error colour in an LDR format)
static int astcd_endpoints(int cem, const uint8_t *vv, int e0[4], int e1[4]) {
    int v[8]; for (int i = 0; i < 8; i++) v[i] = vv[i];
#define SET(E, r, g, b_, a) do { E[0] = (r); E[1] = (g); E[2] = (b_); E[3] = (a); } while (0)
#define BC(E, r, g, b_, a) SET(E, ((r) + (b_)) >> 1, ((g) + (b_)) >> 1, (b_), (a))
    switch (cem) {
        case 0: SET(e0, v[0], v[0], v[0], 255); SET(e1, v[1], v[1], v[1], 255); break;
        case 1: { int l0 = (v[0] >> 2) | (v[1] & 0xC0), l1 = l0 + (v[1] & 0x3F); if (l1 > 255) l1 = 255; SET(e0, l0, l0, l0, 255); SET(e1, l1, l1, l1, 255); break; }
        case 4: SET(e0, v[0], v[0], v[0], v[2]); SET(e1, v[1], v[1], v[1], v[3]); break;
        case 5: astcd_bts(&v[1], &v[0]); astcd_bts(&v[3], &v[2]);
            SET(e0, v[0], v[0], v[0], v[2]); { int l = astcd_clamp(v[0] + v[1]); SET(e1, l, l, l, astcd_clamp(v[2] + v[3])); } break;
        case 6: SET(e0, (v[0] * v[3]) >> 8, (v[1] * v[3]) >> 8, (v[2] * v[3]) >> 8, 255); SET(e1, v[0], v[1], v[2], 255); break;
        case 8: if (v[1] + v[3] + v[5] >= v[0] + v[2] + v[4]) { SET(e0, v[0], v[2], v[4], 255); SET(e1, v[1], v[3], v[5], 255); }
                else { BC(e0, v[1], v[3], v[5], 255); BC(e1, v[0], v[2], v[4], 255); } break;
        case 9: astcd_bts(&v[1], &v[0]); astcd_bts(&v[3], &v[2]); astcd_bts(&v[5], &v[4]);
            if (v[1] + v[3] + v[5] >= 0) { SET(e0, v[0], v[2], v[4], 255); SET(e1, v[0] + v[1], v[2] + v[3], v[4] + v[5], 255); }
            else { BC(e0, v[0] + v[1], v[2] + v[3], v[4] + v[5], 255); BC(e1, v[0], v[2], v[4], 255); } break;
        case 10: SET(e0, (v[0] * v[3]) >> 8, (v[1] * v[3]) >> 8, (v[2] * v[3]) >> 8, v[4]); SET(e1, v[0], v[1], v[2], v[5]); break;
        case 12: if (v[1] + v[3] + v[5] >= v[0] + v[2] + v[4]) { SET(e0, v[0], v[2], v[4], v[6]); SET(e1, v[1], v[3], v[5], v[7]); }
                 else { BC(e0, v[1], v[3], v[5], v[7]); BC(e1, v[0], v[2], v[4], v[6]); } break;
        case 13: astcd_bts(&v[1], &v[0]); astcd_bts(&v[3], &v[2]); astcd_bts(&v[5], &v[4]); astcd_bts(&v[7], &v[6]);
            if (v[1] + v[3] + v[5] >= 0) { SET(e0, v[0], v[2], v[4], v[6]); SET(e1, v[0] + v[1], v[2] + v[3], v[4] + v[5], v[6] + v[7]); }
            else { BC(e0, v[0] + v[1], v[2] + v[3], v[4] + v[5], v[6] + v[7]); BC(e1, v[0], v[2], v[4], v[6]); } break;
        default: return 0;
    }
#undef SET
#undef BC
    for (int i = 0; i < 4; i++) { e0[i] = astcd_clamp(e0[i]); e1[i] = astcd_clamp(e1[i]); }
    return 1;
}
static void astcd_fill(uint8_t *out, size_t stride, int bw, int bh, const uint8_t c[4]) {
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) memcpy(out + (size_t)y * stride + (size_t)x * 4, c, 4);
}
static inline uint64_t astcd_rev64(uint64_t v) {
    v = ((v >> 1) & 0x5555555555555555ull) | ((v & 0x5555555555555555ull) << 1);
    v = ((v >> 2) & 0x3333333333333333ull) | ((v & 0x3333333333333333ull) << 2);
    v = ((v >> 4) & 0x0F0F0F0F0F0F0F0Full) | ((v & 0x0F0F0F0F0F0F0F0Full) << 4);
    v = ((v >> 8) & 0x00FF00FF00FF00FFull) | ((v & 0x00FF00FF00FF00FFull) << 8);
    v = ((v >> 16) & 0x0000FFFF0000FFFFull) | ((v & 0x0000FFFF0000FFFFull) << 16);
    return (v >> 32) | (v << 32);
}
// One 16-byte block of bw x bh texels into RGBA8 texels at out (rows of stride bytes). Returns 1, or 0 for the error colour.
static int astc_decode_block(const uint8_t *blk, int bw, int bh, int srgb, uint8_t *out, size_t stride) {
    static const uint8_t ERR[4] = {255, 0, 255, 255};
    uint64_t b[2]; memcpy(b, blk, 16);
    uint32_t mode = (uint32_t)(b[0] & 0x7FF);
    if ((mode & 0x1FF) == 0x1FC) {   // void extent: one colour
        if (mode & 0x200) { astcd_fill(out, stride, bw, bh, ERR); return 0; }   // HDR
        if (((b[0] >> 10) & 3) != 3) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
        uint32_t s0 = (uint32_t)((b[0] >> 12) & 0x1FFF), s1 = (uint32_t)((b[0] >> 25) & 0x1FFF), t0 = (uint32_t)((b[0] >> 38) & 0x1FFF), t1 = (uint32_t)((b[0] >> 51) & 0x1FFF);
        int all = s0 == 0x1FFF && s1 == 0x1FFF && t0 == 0x1FFF && t1 == 0x1FFF;
        if (!all && (s0 >= s1 || t0 >= t1)) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
        uint8_t c[4]; for (int i = 0; i < 4; i++) c[i] = (uint8_t)((b[1] >> (16 * i + 8)) & 0xFF);
        astcd_fill(out, stride, bw, bh, c); return 1;
    }
    int xw, yw, dual, wq;
    if (!astcd_block_mode(mode, &xw, &yw, &dual, &wq) || xw > bw || yw > bh) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
    int nw = xw * yw * (dual + 1), wbits = astcd_ise_bits(nw, wq);
    if (nw > 64 || wbits < 24 || wbits > 96) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
    int parts = (int)((b[0] >> 11) & 3) + 1;
    if (dual && parts == 4) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
    int below = 128 - wbits, cem[4], extra = 0, seed = 0;
    if (parts == 1) cem[0] = (int)((b[0] >> 13) & 0xF);
    else {
        seed = (int)((b[0] >> 13) & 0x3FF);
        extra = 3 * parts - 4;
        uint32_t enc = (uint32_t)((b[0] >> 23) & 0x3F) | (astcd_gb(b, below - extra, extra, 128) << 6);
        uint32_t sel = enc & 3;
        if (sel == 0) { for (int i = 0; i < parts; i++) cem[i] = (int)((enc >> 2) & 0xF); extra = 0; }
        else {
            int pos = 2, base = (int)sel - 1;
            for (int i = 0; i < parts; i++) cem[i] = (int)((((enc >> pos++) & 1) + base) << 2);
            for (int i = 0; i < parts; i++) { cem[i] += (int)((enc >> pos) & 3); pos += 2; }
        }
        below -= extra;
    }
    int nv = 0; for (int i = 0; i < parts; i++) nv += ((cem[i] >> 2) + 1) * 2;
    if (nv > 18) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
    int start = parts == 1 ? 17 : 29, cbits = below - (dual ? 2 : 0) - start, cq = 20;
    if (cbits < 0) cbits = 0;
    while (cq >= 0 && astcd_ise_bits(nv, cq) > cbits) cq--;
    if (cq < 4) { astcd_fill(out, stride, bw, bh, ERR); return 0; }
    int plane2 = dual ? (int)astcd_gb(b, below - 2, 2, 128) : -1;
    uint8_t lo[64], tq[64], cv[18];
    astcd_ise_decode(b, start, start + astcd_ise_bits(nv, cq), nv, cq, lo, tq);
    for (int i = 0; i < nv; i++) cv[i] = astcd_unq_color(cq, lo[i], tq[i]);
    int e0[4][4], e1[4][4], hdr[4] = {0};   // an HDR mode makes its own partition's texels the error colour (as astcenc does)
    for (int i = 0, k = 0; i < parts; i++) { if (!astcd_endpoints(cem[i], cv + k, e0[i], e1[i])) hdr[i] = 1; k += ((cem[i] >> 2) + 1) * 2; }
    uint64_t r[2] = {astcd_rev64(b[1]), astcd_rev64(b[0])};   // weights fill the block from its top bit down
    astcd_ise_decode(r, 0, wbits, nw, wq, lo, tq);
    uint8_t pw[2][64 + 16]; memset(pw, 0, sizeof pw);
    for (int i = 0; i < nw; i++) pw[dual ? (i & 1) : 0][dual ? i >> 1 : i] = astcd_unq_weight(wq, lo[i], tq[i]);
    int ds = (1024 + bw / 2) / (bw - 1), dt = (1024 + bh / 2) / (bh - 1), small = bw * bh < 31;
    uint32_t c0[4][4], c1[4][4];
    for (int p = 0; p < parts; p++) for (int c = 0; c < 4; c++) {
        c0[p][c] = srgb ? (uint32_t)(e0[p][c] << 8 | 0x80) : (uint32_t)(e0[p][c] << 8 | e0[p][c]);
        c1[p][c] = srgb ? (uint32_t)(e1[p][c] << 8 | 0x80) : (uint32_t)(e1[p][c] << 8 | e1[p][c]);
    }
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
        int gs = (ds * x * (xw - 1) + 32) >> 6, gt = (dt * y * (yw - 1) + 32) >> 6, js = gs >> 4, fs = gs & 0xF, jt = gt >> 4, ft = gt & 0xF;
        int v0 = js + jt * xw, w11 = (fs * ft + 8) >> 4, w10 = ft - w11, w01 = fs - w11, w00 = 16 - fs - ft + w11, w[2];
        for (int pl = 0; pl <= dual; pl++) {
            const uint8_t *g = pw[pl];
            w[pl] = (g[v0] * w00 + g[v0 + 1] * w01 + g[v0 + xw] * w10 + g[v0 + xw + 1] * w11 + 8) >> 4;
        }
        int p = parts > 1 ? astcd_partition(seed, x, y, 0, parts, small) : 0;
        uint8_t *o = out + (size_t)y * stride + (size_t)x * 4;
        if (hdr[p]) { memcpy(o, ERR, 4); continue; }
        for (int c = 0; c < 4; c++) {
            int wt = c == plane2 ? w[1] : w[0];
            o[c] = (uint8_t)(((c0[p][c] * (uint32_t)(64 - wt) + c1[p][c] * (uint32_t)wt + 32) >> 6) >> 8);
        }
    }
    return 1;
}
// A w x h texel region of bw x bh blocks (rows of src_pitch bytes) into RGBA8 texels (rows of dst_pitch bytes); edge blocks clipped
static void astc_decode_rows(const uint8_t *src, size_t src_pitch, int bw, int bh, int srgb, uint32_t w, uint32_t h, uint8_t *dst, size_t dst_pitch) {
    uint8_t tmp[12 * 12 * 4];
    for (uint32_t by = 0; by < (h + bh - 1) / bh; by++) for (uint32_t bx = 0; bx < (w + bw - 1) / bw; bx++) {
        astc_decode_block(src + by * src_pitch + bx * 16, bw, bh, srgb, tmp, (size_t)bw * 4);
        uint32_t n = w - bx * bw < (uint32_t)bw ? w - bx * bw : (uint32_t)bw;
        for (int y = 0; y < bh && by * bh + y < h; y++)
            memcpy(dst + (size_t)(by * bh + y) * dst_pitch + (size_t)bx * bw * 4, tmp + (size_t)y * bw * 4, (size_t)n * 4);
    }
}
