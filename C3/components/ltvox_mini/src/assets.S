.section .rodata.ltvox_mini,"a",@progbits
    .balign 16
    .global mini_base,mini_end,mini_voices,mini_voices_end
mini_base:
    .incbin "voice.s64"
mini_end:
    .balign 16
mini_voices:
    .incbin "fast/01.lva"
    .incbin "fast/02.lva"
    .incbin "fast/03.lva"
mini_voices_end:
