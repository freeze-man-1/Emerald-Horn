// The letters of the port's own windows, and of the game's text if outlines are wanted.
// The build says where the file is.
// M PLUS 1p Medium, SIL Open Font License 1.1: licenses/MPLUS1p-OFL.txt
#ifdef _WIN32
__asm__(".section .rdata,\"dr\"\n.balign 16\n.globl ed_font_begin\ned_font_begin:\n.incbin \"" ED_FONT_FILE "\"\n.globl ed_font_end\ned_font_end:\n.byte 0\n.text\n");
#else
__asm__(".pushsection .rodata\n.balign 16\n.globl ed_font_begin\ned_font_begin:\n.incbin \"" ED_FONT_FILE "\"\n.globl ed_font_end\ned_font_end:\n.byte 0\n.popsection\n");
#endif
