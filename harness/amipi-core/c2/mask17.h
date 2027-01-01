/* SPDX-License-Identifier: MPL-2.0
 * CM4, full global alpha. The mask remains per pixel. Split RGB565PC
 * into bytes and issue three independent multiply-accumulates before
 * rounding. LD1/ST1 keep byte order on the big-endian worker.
 * Round each product sum p using (p + round(p/256) + 128) >> 8.
 * Count must be positive and divisible by eight. */
#if defined(__aarch64__) && defined(__ELF__)
extern void mask17(uint8_t *,const uint8_t *,const uint8_t *,unsigned);
__asm__(
".pushsection .text.mask17,\"ax\",%progbits\n"
".balign 32\n"
".global mask17\n"
".type mask17,%function\n"
"mask17:\n"
" stp q0,q1,[sp,#-176]!\n"
" stp q2,q3,[sp,#32]\n"
" stp q4,q5,[sp,#64]\n"
" stp q6,q7,[sp,#96]\n"
" stp q16,q17,[sp,#128]\n"
" str q18,[sp,#160]\n"
" movi v4.8b,#31\n"
" movi v5.8b,#63\n"
".balign 32\n"
"1:\n"
" ld1 {v0.16b},[x1],#16\n"
" ld1 {v1.16b},[x0]\n"
" ld1 {v2.8b},[x2],#8\n"
" ushr v6.8h,v0.8h,#11\n"
" ushr v7.8h,v1.8h,#11\n"
" mvn v3.8b,v2.8b\n"
" xtn v6.8b,v6.8h\n"
" xtn v7.8b,v7.8h\n"
" umull v16.8h,v6.8b,v2.8b\n"
" umlal v16.8h,v7.8b,v3.8b\n"
" shrn v6.8b,v0.8h,#5\n"
" shrn v7.8b,v1.8h,#5\n"
" xtn v0.8b,v0.8h\n"
" xtn v1.8b,v1.8h\n"
" and v6.8b,v6.8b,v5.8b\n"
" and v7.8b,v7.8b,v5.8b\n"
" and v0.8b,v0.8b,v4.8b\n"
" and v1.8b,v1.8b,v4.8b\n"
" umull v17.8h,v6.8b,v2.8b\n"
" umull v18.8h,v0.8b,v2.8b\n"
" umlal v17.8h,v7.8b,v3.8b\n"
" umlal v18.8h,v1.8b,v3.8b\n"
" urshr v6.8h,v16.8h,#8\n"
" urshr v7.8h,v17.8h,#8\n"
" urshr v0.8h,v18.8h,#8\n"
" raddhn v6.8b,v16.8h,v6.8h\n"
" raddhn v7.8b,v17.8h,v7.8h\n"
" raddhn v0.8b,v18.8h,v0.8h\n"
" ushll v6.8h,v6.8b,#3\n"
" ushll v7.8h,v7.8b,#5\n"
" uxtl v0.8h,v0.8b\n"
" shl v6.8h,v6.8h,#8\n"
" orr v0.16b,v0.16b,v7.16b\n"
" orr v0.16b,v0.16b,v6.16b\n"
" st1 {v0.16b},[x0],#16\n"
" subs w3,w3,#8\n"
" b.ne 1b\n"
" ldr q18,[sp,#160]\n"
" ldp q16,q17,[sp,#128]\n"
" ldp q6,q7,[sp,#96]\n"
" ldp q4,q5,[sp,#64]\n"
" ldp q2,q3,[sp,#32]\n"
" ldp q0,q1,[sp],#176\n"
" ret\n"
".size mask17,.-mask17\n"
".popsection\n");
#else
static void mask17(uint8_t *d,const uint8_t *s,const uint8_t *m,unsigned n){
    pi5MaskSpan(d,s,m,255,n);
}
#endif
