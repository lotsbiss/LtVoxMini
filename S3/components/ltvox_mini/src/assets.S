    .section .rodata.ltvox_mini,"a",@progbits
    .balign 16
#ifdef LTVOX_MINI_S3_OPT
    // The first band matrix is at offset 4 mod 16 in the original blob.
    .space 12
#endif
    .global ltvox_mini_blob
    .global ltvox_mini_blob_end
ltvox_mini_blob:
    .incbin "voice.s64"
ltvox_mini_blob_end:

    .balign 16
#ifdef LTVOX_MINI_S3_OPT
    // Align each .lva frame_out row and keep band_out rows even-lane aligned.
    .space 14
#endif
    .global ltvox_mini_voices
    .global ltvox_mini_voices_end
ltvox_mini_voices:
    .incbin "fast/01.lva"
    .incbin "fast/02.lva"
    .incbin "fast/03.lva"
ltvox_mini_voices_end:
