// The vehicles whose metal crumples, built straight into the program.
#if defined(__APPLE__)
#define NAME(x) _##x
    .const_data
#else
#define NAME(x) x
    .section .rodata
#endif
    .globl NAME(vern_vehicles)
    .balign 16
NAME(vern_vehicles):
    .incbin "vehicles.bin"
#if defined(__linux__) && defined(__ELF__)
    .section .note.GNU-stack, "", %progbits
#endif
