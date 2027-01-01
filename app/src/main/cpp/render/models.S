// The detailed models, built straight into the program.
#if defined(__APPLE__)
#define NAME(x) _##x
    .const_data
#else
#define NAME(x) x
    .section .rodata
#endif
    .globl NAME(vern_models)
    .balign 16
NAME(vern_models):
    .incbin "models.bin"
#if defined(__linux__) && defined(__ELF__)
    .section .note.GNU-stack, "", %progbits
#endif
