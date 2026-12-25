/* fonts.rc for Linux */
#define FONT(name, file) .balign 16; .global tsuki_font_##name; .hidden tsuki_font_##name; .global tsuki_font_##name##_end; .hidden tsuki_font_##name##_end; tsuki_font_##name: .incbin file; tsuki_font_##name##_end:
.section .rodata
FONT(regular, "fonts/Figtree-Regular.ttf")
FONT(medium, "fonts/Figtree-Medium.ttf")
FONT(semibold, "fonts/Figtree-SemiBold.ttf")
FONT(bold, "fonts/Figtree-Bold.ttf")
FONT(display, "fonts/Sora-SemiBold.ttf")
.section .note.GNU-stack,"",%progbits
