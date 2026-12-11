/* ZRZ=1: the game's single-precision helpers while a demo plays (ld --wrap, game.mk's link rule).
 * __wrap_X runs zrz.c's round-toward-zero version when demo_playing is set, else libgcc's (sqrtf: always; ZRZ=2: always, so
 * that what a demo's stage loads derives as the console does too). Both are tail
 * branches: the arguments are in r0/r1 and the result in r0, as for the helper itself. Only ip is used. */
    .syntax unified
    .arm
    .text

    .macro WRAP name, zrz, always=0
    .global __wrap_\name
    .type   __wrap_\name, %function
__wrap_\name:
    .if \always
    b       \zrz
    .else
    .ifdef ZRZ_ALWAYS
    b       \zrz
    .else
    ldr     ip, =demo_playing
    ldr     ip, [ip]
    cmp     ip, #0
    bne     \zrz
    b       __real_\name
    .endif
    .endif
    .ltorg
    .size   __wrap_\name, . - __wrap_\name
    .endm

    WRAP __aeabi_fadd,  zrz_fadd
    WRAP __aeabi_fsub,  zrz_fsub
    WRAP __aeabi_frsub, zrz_frsub
    WRAP __aeabi_fmul,  zrz_fmul
    WRAP __aeabi_fdiv,  zrz_fdiv
    WRAP __aeabi_i2f,   zrz_i2f
    WRAP __aeabi_ui2f,  zrz_ui2f
    /* sqrtf: no `__real_sqrtf` to fall back on (the link has no sqrtf of its own once --wrap takes every reference: the
 * conditional form branched to itself and the game never left its start), so it is always the round-toward-zero one */
    WRAP sqrtf,         zrz_fsqrt, 1

/* fmaf(a, b, c): the call the zfma plugin (tools/gcc-zfma) makes for a product the console fuses into its sum.
 * Under a demo: one rounding toward zero (zrz_fmaf). Otherwise: the product and the sum as the game ran them before
 * the plugin, through __aeabi_fmul and __aeabi_fadd (wrapped as above), so that off a demo nothing changes. */
    .global fmaf
    .type   fmaf, %function
fmaf:
    .ifndef ZRZ_ALWAYS
    .ifndef ZRZ_FMAF_ALWAYS
    ldr     ip, =demo_playing
    ldr     ip, [ip]
    cmp     ip, #0
    beq     1f
    .endif
    .endif
    b       zrz_fmaf
1:
    push    {r4, lr}
    mov     r4, r2
    bl      __aeabi_fmul
    mov     r1, r4
    pop     {r4, lr}
    b       __aeabi_fadd
    .ltorg
    .size   fmaf, . - fmaf
