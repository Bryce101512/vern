// The models covered with pictures, built straight into the program.
#if defined(__APPLE__)
#define NAME(x) _##x
    .const_data
#else
#define NAME(x) x
    .section .rodata
#endif
    .globl NAME(vern_gear)
    .balign 16
NAME(vern_gear):
    .incbin "gear.bin"
#if defined(__linux__) && defined(__ELF__)
    .section .note.GNU-stack, "", %progbits
#endif
