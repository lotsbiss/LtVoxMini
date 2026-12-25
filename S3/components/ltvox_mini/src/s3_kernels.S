// Windowed ABI. All vector reads are 16-byte aligned. Even in the
// worst case 48 * 128 * 128 fits in signed 32 bits. ACCX[31:0] is exact.
// a2 = int32 destination, a3 = activations, a4 = weights, a5 = count.
.section .iram1.ltvox_mini,"ax",@progbits
.p2align 2
.global ltvox_mini_dot48
.type ltvox_mini_dot48,@function
ltvox_mini_dot48:
    entry a1, 32
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q2, a3, 16
    loop a5, .Lend48
        ee.zero.accx
        ee.vld.128.ip q6, a4, 16
        ee.vmulas.s8.accx.ld.ip q7, a4, 16, q0, q6
        ee.vmulas.s8.accx.ld.ip q6, a4, 16, q1, q7
        ee.vmulas.s8.accx q2, q6
        rur.accx_0 a6
        s32i.n a6, a2, 0
        addi.n a2, a2, 4
.Lend48:
    retw.n
.size ltvox_mini_dot48, .-ltvox_mini_dot48

// Each pair of 24-byte rows advances by exactly three aligned vectors.
// Windows [0,48) and [16,64) share the two central vectors. Lanes
// outside each row are zero in the activations, not in the model.
// The last vector of one pair is the first vector of the next pair.
.p2align 2
.global ltvox_mini_dot24x2
.type ltvox_mini_dot24x2,@function
ltvox_mini_dot24x2:
    entry a1, 32
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    ee.vld.128.ip q2, a3, 16
    ee.vld.128.ip q3, a3, 16
    ee.vld.128.ip q4, a3, 16
    ee.vld.128.ip q5, a3, 16
    ee.vld.128.ip q6, a4, 16
    loop a5, .Lend24
        ee.zero.accx
        ee.vmulas.s8.accx.ld.ip q7, a4, 16, q0, q6
        ee.vmulas.s8.accx.ld.ip q6, a4, 16, q1, q7
        ee.vmulas.s8.accx q2, q6
        rur.accx_0 a6
        ee.zero.accx
        ee.vmulas.s8.accx q3, q7
        ee.vmulas.s8.accx.ld.ip q6, a4, 16, q4, q6
        ee.vmulas.s8.accx q5, q6
        rur.accx_0 a7
        s32i.n a6, a2, 0
        s32i.n a7, a2, 4
        addi.n a2, a2, 8
.Lend24:
    retw.n
.size ltvox_mini_dot24x2, .-ltvox_mini_dot24x2

// Contiguous run of radix-2 inverse butterflies, no register spills.
// a2,a3 = real/imag first half; a4 = byte stride to second half.
// a5 = sin[j*step]; a6 = step in bytes; a7 = positive count.
.p2align 2
.global ltvox_mini_ifft_run
.type ltvox_mini_ifft_run,@function
ltvox_mini_ifft_run:
    entry a1, 32
    mov a15, a7
    add a7, a3, a4
    add a4, a2, a4
    loop a15, .Lifft_done
#ifdef LTVOX_MINI_FLASH_LOOKUP
        // Both non-unit Q31 values are ready in adjacent words.
        l32i.n a9, a5, 0
        l32i.n a8, a5, 4
#else
        addmi a8, a5, 0x400
        l32i.n a9, a5, 0
        l32i.n a8, a8, 0
#endif
        l32i.n a10, a4, 0
        l32i.n a11, a7, 0
        add a5, a5, a6

        // Unit rotations are handled separately. Convert the remaining
        // Q30 twiddles to Q31 and keep only the high 32-bit products.
        // The subtraction cancels the floor bias. Add one to the sum.
#ifndef LTVOX_MINI_FLASH_LOOKUP
        add.n a8, a8, a8
        add.n a9, a9, a9
#endif
        mulsh a12, a10, a8
        mulsh a13, a11, a9
        mulsh a14, a10, a9
        mulsh a15, a11, a8
        sub a12, a12, a13
        add.n a13, a14, a15
        add.n a12, a12, a12
        addi.n a13, a13, 1
        add.n a13, a13, a13
        l32i.n a8, a2, 0
        l32i.n a9, a3, 0
        sub a10, a8, a12
        sub a11, a9, a13
        add.n a8, a8, a12
        add.n a9, a9, a13
        s32i.n a10, a4, 0
        s32i.n a11, a7, 0
        s32i.n a8, a2, 0
        s32i.n a9, a3, 0
        addi.n a4, a4, 4
        addi.n a7, a7, 4
        addi.n a2, a2, 4
        addi.n a3, a3, 4
.Lifft_done:
    retw.n
.size ltvox_mini_ifft_run, .-ltvox_mini_ifft_run

// Exact Q26 -> int8 dynamic quantization. Match quant() in neural.c,
// including INT32_MIN, zero vectors and round-to-nearest-even ties.
// a2=x, a3=q, a4=n>0. Keep SAR constant over the output loop.
.section .text.ltvox_mini_quant,"ax",@progbits
.p2align 2
.global ltvox_mini_quant
.type ltvox_mini_quant,@function
ltvox_mini_quant:
    entry a1, 32
    movi.n a5, 0
    mov.n a6, a2
    loop a4, .Lpeak_end
        l32i.n a8, a6, 0
        addi.n a6, a6, 4
        abs a8, a8
        maxu a5, a5, a8
.Lpeak_end:
    beqz a5, .Lall_zero
    nsau a7, a5
    movi.n a8, 8
    sub a7, a8, a7
    movi.n a8, 0
    max a7, a7, a8
    ssr a7
    addi.n a6, a5, -1
    srl a6, a6
    addi.n a6, a6, 1
    movi.n a8, -1
    quou a6, a8, a6
    loop a4, .Lquant_end
        l32i.n a8, a2, 0
        addi.n a2, a2, 4
        abs a9, a8
        srl a10, a9
        slli a11, a10, 7
        sub a10, a11, a10
        muluh a10, a10, a6
        slli a11, a9, 7
        sub a11, a11, a9
        mull a12, a10, a5
        extui a13, a10, 0, 1
        sub a13, a5, a13
        sub a11, a11, a12
        // floor((peak - (z&1))/2) includes exact ties only for odd z.
        srli a13, a13, 1
        saltu a12, a13, a11
        add.n a10, a10, a12
        neg a11, a10
        movltz a10, a11, a8
        s8i a10, a3, 0
        addi.n a3, a3, 1
.Lquant_end:
    addi a2, a5, 63
    movi a3, 127
    quou a2, a2, a3
    add.n a2, a2, a5
    retw.n
.Lall_zero:
    loop a4, .Lclear_end
        s8i a5, a3, 0
        addi.n a3, a3, 1
.Lclear_end:
    movi.n a2, 0
    retw.n
.size ltvox_mini_quant, .-ltvox_mini_quant

// Output projection of the speaker adapters. All weights are Q12.
// a2=dst, a3=low and high activation vectors, a4=weights, a5=bias,
// a6=rows. Export both signed 40-bit sums before recombination.
.section .iram1.ltvox_mini,"ax",@progbits
.macro MINI_HEAD cols, stride
.p2align 2
.global ltvox_mini_head\cols
.type ltvox_mini_head\cols,@function
ltvox_mini_head\cols:
    entry a1, 32
    movi.n a14, -1
    srli a14, a14, 1
    ee.vld.128.ip q0, a3, 16
.if \cols == 10
    ee.vld.128.ip q1, a3, 16
.endif
    ee.vld.128.ip q2, a3, 16
.if \cols == 10
    ee.vld.128.ip q3, a3, 16
.endif
    loop a6, .Lhead_done\@
        ee.zero.accx
        ee.vld.128.ip q4, a4, 16
.if \cols == 10
        ee.vmulas.s16.accx.ld.ip q5, a4, 16, q0, q4
        ee.vmulas.s16.accx q1, q5
        addi a4, a4, 48
.else
        ee.vmulas.s16.accx q0, q4
.endif
        rur.accx_0 a8
        rur.accx_1 a9
        ee.zero.accx
        ee.vmulas.s16.accx q2, q4
.if \cols == 10
        ee.vmulas.s16.accx q3, q5
.endif
        rur.accx_0 a10
        rur.accx_1 a11
        // Rounding the low sum first is exact: the upper sum is
        // multiplied by 65536, a multiple of the Q12 divisor.
        ssai 12
        extui a12, a8, 11, 1
        sext a9, a9, 7
        src a8, a9, a8
        add.n a8, a8, a12
        l16si a7, a5, 0
        addi.n a5, a5, 2*\stride
        slli a7, a7, 14
        add.n a8, a8, a7
        srai a9, a8, 31
        ssai 28
        sext a11, a11, 7
        src a11, a11, a10
        slli a10, a10, 4
        add.n a8, a8, a10
        saltu a12, a8, a10
        add.n a9, a9, a11
        add.n a9, a9, a12
        // Saturate if the high word differs from sign extension.
        srai a12, a9, 31
        xor a12, a12, a14
        srai a13, a8, 31
        xor a13, a13, a9
        movnez a8, a12, a13
        s32i.n a8, a2, 0
        addi a2, a2, 4*\stride
.Lhead_done\@:
    retw.n
.size ltvox_mini_head\cols, .-ltvox_mini_head\cols
.endm
MINI_HEAD 8, 1
MINI_HEAD 10, 4

#ifdef LTVOX_MINI_MIDPOINT
// Windowed ABI. a2 = int32_t sums, a3 = aligned signed input,
// a4 = aligned rows. Padded row widths are 136 and 16 int16_t.
.section .iram1.ltvox_mini,"ax",@progbits
.p2align 2
.global ltvox_mini_mid_in
.type ltvox_mini_mid_in,@function
ltvox_mini_mid_in:
    entry a1, 32
    movi.n a5, 16
    loop a5, .Lmid_input_end
        mov a6, a3
        ee.zero.accx
        ee.vld.128.ip q0, a6, 16
        ee.vld.128.ip q1, a4, 16
        .rept 8
        ee.vmulas.s16.accx.ld.ip q2, a6, 16, q0, q1
        ee.vld.128.ip q3, a4, 16
        ee.vmulas.s16.accx.ld.ip q0, a6, 16, q2, q3
        ee.vld.128.ip q1, a4, 16
        .endr
        ee.vmulas.s16.accx q0, q1
        rur.accx_0 a7
        s32i.n a7, a2, 0
        addi.n a2, a2, 4
.Lmid_input_end:
    retw.n
.size ltvox_mini_mid_in, .-ltvox_mini_mid_in
.p2align 2
.global ltvox_mini_mid_out
.type ltvox_mini_mid_out,@function
ltvox_mini_mid_out:
    entry a1, 32
    ee.vld.128.ip q0, a3, 16
    ee.vld.128.ip q1, a3, 16
    movi.n a5, 65
    loop a5, .Lmid_output_end
        ee.zero.accx
        ee.vld.128.ip q2, a4, 16
        ee.vmulas.s16.accx.ld.ip q3, a4, 16, q2, q0
        ee.vmulas.s16.accx q3, q1
        rur.accx_0 a7
        s32i.n a7, a2, 0
        addi.n a2, a2, 4
.Lmid_output_end:
    retw.n
.size ltvox_mini_mid_out, .-ltvox_mini_mid_out
#endif
