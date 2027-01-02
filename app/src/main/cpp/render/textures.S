// Photographed surfaces and skies, built straight into the program. The files
// are looked up along the include path, so a computer whose graphics driver
// cannot read ASTC can be given a folder with plain pixels instead.
#if defined(__APPLE__)
    .const_data
.macro PICTURE name, file
    .globl _\name
    .globl _\name\()_end
    .balign 16
_\name:
    .incbin "\file"
_\name\()_end:
    .byte 0
.endm
#else
    .section .rodata
.macro PICTURE name, file
    .globl \name
    .globl \name\()_end
    .balign 16
\name:
    .incbin "\file"
\name\()_end:
    .byte 0
.endm
#endif
PICTURE vern_surfaces_color, surfaces_color.vtex
PICTURE vern_surfaces_normal, surfaces_normal.vtex
PICTURE vern_sky, sky.vtex
PICTURE vern_around, around.vtex
PICTURE vern_font, font.vtex
PICTURE vern_noise, noise.vox
PICTURE vern_gear_fine_color, gear_fine_color.vtex
PICTURE vern_gear_fine_normal, gear_fine_normal.vtex
PICTURE vern_gear_fine_mask, gear_fine_mask.vtex
PICTURE vern_gear_props_color, gear_props_color.vtex
PICTURE vern_gear_props_normal, gear_props_normal.vtex
PICTURE vern_gear_props_mask, gear_props_mask.vtex
#if defined(__linux__) && defined(__ELF__)
    .section .note.GNU-stack, "", %progbits
#endif
