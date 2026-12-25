/* Eight output rows share an activation load. int32 accumulators hold
 * at most 48 * 128 * 128. Four temporaries separate loads and multiplies.
 * a0=dst, a1=q, a2=weights, a3=number of eight-row groups. */
.section .iram1.mini_dot,"ax",@progbits
.option push
.option rvc
.macro DOT8 name, cols
.p2align 2
.global \name
.type \name,@function
\name:
    addi sp,sp,-16
    sw s0,0(sp)
    sw s1,4(sp)
    sw s2,8(sp)
    sw s3,12(sp)
.Lrow\@:
    li a4,0
    li a5,0
    li a6,0
    li a7,0
    li s0,0
    li s1,0
    li s2,0
    li s3,0
    mv t5,a1
    addi t6,a1,\cols
.Lcol\@:
    .irp k,0,1,2,3,4,5,6,7,8,9,10,11
        lb t0,\k(t5)
        lb t1,\k(a2)
        lb t2,\cols+\k(a2)
        lb t3,2*\cols+\k(a2)
        lb t4,3*\cols+\k(a2)
        mul t1,t1,t0
        mul t2,t2,t0
        mul t3,t3,t0
        mul t4,t4,t0
        add a4,a4,t1
        add a5,a5,t2
        add a6,a6,t3
        add a7,a7,t4
        lb t1,4*\cols+\k(a2)
        lb t2,5*\cols+\k(a2)
        lb t3,6*\cols+\k(a2)
        lb t4,7*\cols+\k(a2)
        mul t1,t1,t0
        mul t2,t2,t0
        mul t3,t3,t0
        mul t4,t4,t0
        add s0,s0,t1
        add s1,s1,t2
        add s2,s2,t3
        add s3,s3,t4
    .endr
    addi t5,t5,12
    addi a2,a2,12
    bne t5,t6,.Lcol\@
    sw a4,0(a0)
    sw a5,4(a0)
    sw a6,8(a0)
    sw a7,12(a0)
    sw s0,16(a0)
    sw s1,20(a0)
    sw s2,24(a0)
    sw s3,28(a0)
    addi a2,a2,7*\cols
    addi a0,a0,32
    addi a3,a3,-1
    bnez a3,.Lrow\@
    lw s0,0(sp)
    lw s1,4(sp)
    lw s2,8(sp)
    lw s3,12(sp)
    addi sp,sp,16
    ret
.size \name,.-\name
.endm
DOT8 mini_dot24,24
DOT8 mini_dot48,48

/* Exact dot products of one 40-wide Q22 vector with two consecutive
 * rows of the signed 16-bit phase table. a0 receives two int64 values. */
.p2align 2
.global mini_phase40
.type mini_phase40,@function
mini_phase40:
    li a4,0
    li a5,0
    li a6,0
    li a7,0
    addi a3,a1,160
.Lphase:
    .irp k,0,1,2,3,4,5,6,7
        lw t0,4*\k(a1)
        lh t1,2*\k(a2)
        lh t2,80+2*\k(a2)
        mulh t3,t0,t1
        mul  t1,t0,t1
        mulh t4,t0,t2
        mul  t2,t0,t2
        add  a4,a4,t1
        sltu t1,a4,t1
        add  a6,a6,t2
        sltu t2,a6,t2
        add  a5,a5,t3
        add  a7,a7,t4
        add  a5,a5,t1
        add  a7,a7,t2
    .endr
    addi a1,a1,32
    addi a2,a2,16
    bne a1,a3,.Lphase
    sw a4,0(a0)
    sw a5,4(a0)
    sw a6,8(a0)
    sw a7,12(a0)
    ret
.size mini_phase40,.-mini_phase40
.option pop
