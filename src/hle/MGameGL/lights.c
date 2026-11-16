/* MGameGL/lights.c — the light manager's methods (its interface's vtable at BASE + 0x11330): a
 * light added (+0x1c, 0x1000b330), the lights chosen for a sphere (+0x20, 0x1000b520), all lit
 * (+0x24, 0x1000b690; +0x18, 0x1000b6b0), the list emptied (+0x14, 0x1000b6e0).
 * Spec: docs/game/hle/MGameGL/lights.md.
 *
 * The manager's state is module globals: the lights, 64 bytes each from [BASE + 0x12964]
 * (32-aligned), their count [BASE + 0x1295c], the count of lights lit [BASE + 0x12958] (what
 * 0x1000c2d0 and the mesh draws 0x1000d290 / 0x1000d440 test), « a light needs the normal »
 * [BASE + 0x12954]. A light's +0x1c is its flags, bit 31 « off for this mesh ». The object
 * itself: +0x10 the lights' room, +0x14 the last call's result, +0x1c the 3D device.
 *
 * LIGHTPROOF builds (a study build, platform/linux/lightproof.c, never shipped): each method
 * reports its write and each reader its read, to prove which item of exe 0x46cfc0 wrote the
 * state a draw lights with (TODO.md NEXT 1, step (1)).
 * Part of MGameGL_hle.c, included there after device.c: one translation unit per module, never
 * compiled alone (src/hle/README.md « Files »). */

/* MGameGL:0x1000b520 (this, sphere) stdcall: with lights ([B+0x1295c] not 0): [B+0x12958] = 0,
 * this+0x14 = 1; for each light the device's +0x108 (0x10003f40: the squared distance of the
 * light's centre (+0..+8) to the sphere's, against the square of the sum of the radii (+0xc
 * each): beyond, -1.0; else the distance stored at [B+0x12948] and returned, x87) compared with
 * 0.0: at or above (in reach), the light's +0x1c bit 31 cleared, [B+0x12958]++, this+0x14 = 0;
 * below or unordered, bit 31 set. eax this+0x14. Without lights: this+0x14 = eax = 0x80004005.
 * Declines a device whose +0x108 is not 0x10003f40. */
static int hle_b520(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = MEM32(sp + 4), sphere = MEM32(sp + 8), n = MEM32(B + 0x1295Cu);
    const uint32_t dev = MEM32(self + 0x1C), vt = MEM32(dev);
    if (n && (MEM32(vt + 0x108) != B + 0x3F40u || n > 4096u))
        return 0;
    LP_WRITE(1);
    /* push ebp; sub esp, 0x1c; edi, esi, ebx saved */
    MEM32(sp - 4) = g_ebp;
    const uint32_t fr = sp - 0x20;
    MEM32(fr + 8) = g_edi, MEM32(fr + 4) = g_esi, MEM32(fr) = g_ebx;
    hle_touch(self + 0x14, 4);
    if (!n) {
        MEM32(self + 0x14) = 0x80004005u;
        g_eax = 0x80004005u;
        hle_flags_test(0);                      /* test eax, eax on the count */
        g_esp = sp + 0xC;
        return 1;
    }
    MEM32(sp - 8) = sphere;                     /* [ebp-4] */
    hle_touch(B + 0x12958u, 4);
    MEM32(B + 0x12958u) = 0;
    MEM32(self + 0x14) = 1;
    const float sx = hle_f32(sphere), sy = hle_f32(sphere + 4), sz = hle_f32(sphere + 8), sr = hle_f32(sphere + 0xC);
    uint32_t L = MEM32(B + 0x12964u), edx = 0;
    float dx = 0, dy = 0, dz = 0, rr = 0, d2 = 0;
    for (uint32_t i = 0; i < n; i++, L += 0x40) {
        /* the call's frame: device, light, sphere; its return slot */
        MEM32(sp - 0x2C) = dev, MEM32(sp - 0x28) = L, MEM32(sp - 0x24) = sphere;
        MEM32(sp - 0x30) = RECOMP_RETADDR;
        dx = (float)(hle_f32(L) - sx), dy = (float)(hle_f32(L + 4) - sy), dz = (float)(hle_f32(L + 8) - sz);
        rr = (float)(hle_f32(L + 0xC) + sr);
        dx = (float)(dx * dx), dy = (float)(dy * dy), dz = (float)(dz * dz), rr = (float)(rr * rr);
        d2 = (float)(dx + dy);
        d2 = (float)(d2 + dz);
        int on;
        if (d2 > rr)                            /* comiss; ja: beyond reach, fld1; fchs */
            on = 0;
        else {                                  /* movss [B+0x12948]; fld: d2 (NaN: unordered, off) */
            hle_touch(B + 0x12948u, 4);
            hle_put_f32(B + 0x12948u, d2);
            on = !(d2 != d2);
        }
        hle_touch(L + 0x1C, 4);
        if (on) {                               /* the light's flags & 0xffffff, one more lit */
            MEM32(L + 0x1C) &= 0xFFFFFFu;
            MEM32(B + 0x12958u) += 1;
            MEM32(self + 0x14) = 0;
            edx = 0;
        } else {
            MEM32(L + 0x1C) |= 0x80000000u;
            edx = vt;
        }
    }
    hle_x87_clear_from(7);                      /* each light's fld popped by the fcomp */
    g_xmm[0] = ss(d2), g_xmm[1] = ss(dy), g_xmm[2] = ss(dz), g_xmm[3] = ss(rr);
    g_ecx = sphere, g_edx = edx;
    g_eax = MEM32(self + 0x14);
    g_flag_k = FK_CMP, g_flag_a = n, g_flag_b = n, g_flag_cf = 0;   /* cmp esi, [count]: equal */
    g_esp = sp + 0xC;
    return 1;
}

/* MGameGL:0x1000b690 (this) stdcall: [B+0x12958] = the count (every light lit, their flags
 * left as they are), this+0x14 = 0; eax 0, edx this. */
static int hle_b690(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    LP_WRITE(2);
    const uint32_t self = MEM32(sp + 4);
    hle_touch(B + 0x12958u, 4);
    MEM32(B + 0x12958u) = MEM32(B + 0x1295Cu);
    hle_touch(self + 0x14, 4);
    MEM32(self + 0x14) = 0;
    g_eax = 0, g_edx = self;
    hle_flags_test(0);                          /* xor eax, eax */
    g_esp = sp + 8;
    return 1;
}

/* MGameGL:0x1000b6b0 (this, on) stdcall: [B+0x12958] = on ? the count : 0 (the flags left as
 * they are); eax that value, the flags of test on. */
static int hle_b6b0(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    LP_WRITE(3);
    const uint32_t on = MEM32(sp + 8);
    hle_flags_test(on);
    hle_touch(B + 0x12958u, 4);
    g_eax = on ? MEM32(B + 0x1295Cu) : 0;
    MEM32(B + 0x12958u) = g_eax;
    g_esp = sp + 0xC;
    return 1;
}

/* MGameGL:0x1000b6e0 (this) stdcall: no light: [B+0x12954], [B+0x12958], [B+0x1295c] = 0;
 * eax 0. */
static int hle_b6e0(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    LP_WRITE(4);
    hle_touch(B + 0x12954u, 12);
    MEM32(B + 0x12954u) = MEM32(B + 0x12958u) = MEM32(B + 0x1295Cu) = 0;
    g_eax = 0;
    hle_flags_test(0);                          /* xor eax, eax */
    g_esp = sp + 8;
    return 1;
}

/* MGameGL:0x1000b330 (this, desc) stdcall: a light added at the end of the list, read from desc
 * (+0 a packed colour, blue in the low byte; +4 its reach; +8 a word copied; +0xc its flags;
 * +0x10 a point or, flags bit 3, a direction). With no room (the count at this+0x10 or more):
 * this+0x14 = eax = 0x80070057. Else into the next 64-byte light L: bit 3 set, L+0 the current
 * matrix's translation (row 3, 16 bytes) and L+0x10 the direction through its 3x3, else L+0
 * the point through the matrix (four lanes); then L+0xc the reach, L+0x1c the flags' low 24
 * bits. Unless flag bit 4, the device's +0xf8 (0x10003da0: the light's sphere against the view)
 * must answer non-zero, else this+0x14 = eax = 1 and the light is not counted. Then L+0x20,
 * +0x24, +0x28 the colour's red, green, blue as floats (x87 fild), L+0x2c desc+8, L+0x30 the
 * reach squared (x87, stored as float), L+0x34 1 / that float (x87 in 53 bits, stored as
 * float), L+0x38 0; flag bit 2 sets [B+0x12954]; the count and the lit count one more,
 * this+0x14 = eax = 0. Declines a device whose +0xf8 is not 0x10003da0. */
static int hle_b330(void)
{
    const uint32_t B = BASE_MGameGL, sp = g_esp;
    if (MEM32(sp) != RECOMP_RETADDR)
        return 0;
    const uint32_t self = MEM32(sp + 4), desc = MEM32(sp + 8), dev = MEM32(self + 0x1C);
    const uint32_t n = MEM32(B + 0x1295Cu), flags = MEM32(desc + 0xC);
    if (n < MEM32(self + 0x10) && !(flags & 0x10) && MEM32(MEM32(dev) + 0xF8) != B + 0x3DA0u)
        return 0;
    LP_WRITE(5);
    /* push ebp; mov ebp, esp; sub esp, 0x2c; ebx saved */
    const uint32_t ebp = sp - 4;
    MEM32(ebp) = g_ebp;
    MEM32(ebp - 0x2C) = g_ebx;
    hle_touch(self + 0x14, 4);
    if (n >= MEM32(self + 0x10)) {              /* cmp eax, [ebx+0x10]; jae */
        MEM32(self + 0x14) = 0x80070057u;
        g_eax = 0x80070057u;
        g_flag_k = FK_CMP, g_flag_a = n, g_flag_b = MEM32(self + 0x10), g_flag_cf = 0;
        g_esp = sp + 0xC;
        return 1;
    }
    const uint32_t L = MEM32(B + 0x12964u) + n * 0x40u, m = MEM32(B + 0x12C68u);
    MEM32(ebp - 0x20) = L;
    const float x = hle_f32(desc + 0x10), y = hle_f32(desc + 0x14), z = hle_f32(desc + 0x18);
    xmm_t v0, v1, v2;
    for (int k = 0; k < 4; k++) {
        const uint32_t c = 4u * (uint32_t)k;
        v0.f32[k] = (float)(x * hle_f32(m + c));
        v1.f32[k] = (float)(y * hle_f32(m + 0x10 + c));
        v2.f32[k] = (float)(z * hle_f32(m + 0x20 + c));
    }
    hle_touch(L, 0x3C);
    if (flags & 8) {                            /* a direction: row 3 at L, the 3x3's product at L+0x10 */
        const xmm_t t = ld4(m + 0x30);
        memcpy((void *)ADDR(L), &t, 16);
        add4(&v0, &v1);
        add4(&v0, &v2);
        memcpy((void *)ADDR(L + 0x10), &v0, 16);
        g_xmm[7] = t;
    } else {                                    /* a point: (x row0 + row3) + (y row1 + z row2) */
        const xmm_t t = ld4(m + 0x30);
        add4(&v0, &t);
        add4(&v1, &v2);
        add4(&v0, &v1);
        memcpy((void *)ADDR(L), &v0, 16);
    }
    g_xmm[0] = v0, g_xmm[1] = v1, g_xmm[2] = v2;
    MEM32(L + 0xC) = MEM32(desc + 4);
    MEM32(L + 0x1C) = flags & 0xFFFFFFu;
    g_ecx = L;
    g_eax = L, g_edx = MEM32(L + 0x1C);
    if (!(flags & 0x10)) {                      /* the device's +0xf8 (this, L) */
        const uint32_t s = ebp - 0x34;
        MEM32(s) = dev, MEM32(s + 4) = L;
        MEM32(s - 4) = RECOMP_RETADDR;
        g_edx = MEM32(dev);
        if (!gl_method_at(B + 0x3DA0u, s - 4)) {
            g_esp = s - 4;
            sub_10003DA0();
        }
        if (!g_eax) {                           /* test eax, eax; je: not in view, not counted */
            hle_flags_test(0);
            MEM32(self + 0x14) = 1;
            g_eax = 1;
            g_esp = sp + 0xC;
            return 1;
        }
    }
    const uint32_t c = MEM32(desc);
    const uint32_t r = (c >> 16) & 0xFF, gr = (c >> 8) & 0xFF, b = c & 0xFF;
    hle_put_f32(L + 0x20, (float)r);
    hle_put_f32(L + 0x24, (float)gr);
    hle_put_f32(L + 0x28, (float)b);
    MEM32(ebp - 0x18) = b, MEM32(ebp - 0x14) = 0;   /* the fild's qword, as the last one left it */
    MEM32(L + 0x2C) = MEM32(desc + 8);
    const double reach = hle_f(desc + 4);
    const float r2 = (float)(reach * reach);
    hle_put_f32(L + 0x30, r2);
    hle_put_f32(L + 0x34, (float)(1.0 / (double)r2));
    MEM32(L + 0x38) = 0;
    hle_x87_clear_from(6);                      /* went two deep (1.0, then each value), all popped */
    if (MEM32(L + 0x1C) & 4) {
        hle_touch(B + 0x12954u, 4);
        MEM32(B + 0x12954u) = 1;
    }
    hle_touch(B + 0x12958u, 8);
    MEM32(B + 0x1295Cu) += 1;
    MEM32(B + 0x12958u) += 1;
    g_edx = MEM32(B + 0x12958u);
    g_ecx = L;
    MEM32(self + 0x14) = 0;
    g_eax = 0;
    hle_flags_test(0);                          /* xor eax, eax */
    g_esp = sp + 0xC;
    return 1;
}
