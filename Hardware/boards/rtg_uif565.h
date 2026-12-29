/* This Source Code Form is subject to the Mozilla Public License, v. 2.0.
 * If a copy was not distributed with this file, see http://mozilla.org/MPL/2.0/. */
#pragma once
/* Expand one row of a 32x8 UIF block into RGBA8. Caller verifies that the
 * 64 source bytes and optional 32 mask bytes each belong to a single page.
 * Byte LD1/ST1 keep memory order on both AArch64 endiannesses. This leaf
 * explicitly saves every SIMD register used. No FP or saturating operations
 * (guest FPSR and FPCR are live). C callers remain general-register-only. */
#if defined(__aarch64__) && defined(__ELF__)
extern void pi5UifRow(uint8_t *dst, const uint8_t *src, const uint8_t *mask, unsigned alpha);
__asm__(
".pushsection .text.pi5UifRow,\"ax\",%progbits\n"
".balign 32\n"
".global pi5UifRow\n"
".type pi5UifRow,%function\n"
"pi5UifRow:\n"
" stp q0, q1, [sp, #-128]!\n"
" stp q2, q3, [sp, #32]\n"
" stp q4, q5, [sp, #64]\n"
" stp q6, q7, [sp, #96]\n"
" dup v5.8b, w3\n"
" mov w4, #4\n"
" add x5, x0, #64\n"
"1:\n"
" ld1 {v0.16b}, [x1], #16\n"
" mov v4.8b, v5.8b\n"
" cbz x2, 2f\n"
" ld1 {v4.8b}, [x2], #8\n"
" cmp w3, #255\n"
" b.eq 2f\n"
/* Round p/255 using (p + 128 + ((p + 128) >> 8)) >> 8. */
" umull v6.8h, v4.8b, v5.8b\n"
" urshr v7.8h, v6.8h, #8\n"
" add v6.8h, v6.8h, v7.8h\n"
" rshrn v4.8b, v6.8h, #8\n"
"2:\n"
" ushr v1.8h, v0.8h, #11\n"
" shrn v2.8b, v0.8h, #5\n"
" xtn v3.8b, v0.8h\n"
" xtn v1.8b, v1.8h\n"
" shl v2.8b, v2.8b, #2\n"
" shl v3.8b, v3.8b, #3\n"
" shl v1.8b, v1.8b, #3\n"
" sri v2.8b, v2.8b, #6\n"
" sri v3.8b, v3.8b, #5\n"
" sri v1.8b, v1.8b, #5\n"
/* Eight pixels span two 4x4 utiles, 64 bytes apart. */
" zip1 v6.16b, v1.16b, v2.16b\n"
" zip1 v7.16b, v3.16b, v4.16b\n"
" zip1 v0.8h, v6.8h, v7.8h\n"
" zip2 v1.8h, v6.8h, v7.8h\n"
" st1 {v0.16b}, [x0]\n"
" st1 {v1.16b}, [x5]\n"
" add x0, x0, #256\n"
" add x5, x5, #256\n"
" subs w4, w4, #1\n"
" b.ne 1b\n"
" ldp q6, q7, [sp, #96]\n"
" ldp q4, q5, [sp, #64]\n"
" ldp q2, q3, [sp, #32]\n"
" ldp q0, q1, [sp], #128\n"
" ret\n"
".size pi5UifRow,.-pi5UifRow\n"
".popsection\n");
#else
/* Portable reference for the non-ELF host harness. */
static void pi5UifRow(uint8_t *dst, const uint8_t *src, const uint8_t *mask, unsigned alpha)
{
    for (unsigned i = 0; i < 32; ++i) {
        uint8_t *p = dst + (i >> 3) * 256 + (i & 4) * 16 + (i & 3) * 4;
        unsigned c = src[2*i] | src[2*i+1] << 8;
        unsigned r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        p[0] = r * 8 + r / 4;
        p[1] = g * 4 + g / 16;
        p[2] = b * 8 + b / 4;
        p[3] = mask ? (mask[i] * alpha + 127) / 255 : alpha;
    }
}
#endif
