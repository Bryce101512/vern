// The soldier, made by tools/gear and built straight into the program.
#if defined(__APPLE__)
#define NAME(x) _##x
    .const_data
#else
#define NAME(x) x
    .section .rodata
#endif
    .globl NAME(vern_soldier)
    .balign 16
NAME(vern_soldier):
    .incbin "soldier.bin"
#if defined(__linux__) && defined(__ELF__)
    .section .note.GNU-stack, "", %progbits
#endif
