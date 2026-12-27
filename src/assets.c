/* Files built into the program: the charging pictures and the launch script. Made by tools/charging.py; the fonts are in ui.c. */
#ifdef __APPLE__
#define DATA ".const_data\n"
#else
#define DATA ".section .rodata\n"
#endif
#define STR2(x) #x
#define STR(x) STR2(x)
#define EMBED(name, file) __asm__(DATA ".globl " STR(__USER_LABEL_PREFIX__) #name "\n.balign 16\n" STR(__USER_LABEL_PREFIX__) #name ":\n.incbin \"" file "\"\n.globl " STR(__USER_LABEL_PREFIX__) #name "_end\n" STR(__USER_LABEL_PREFIX__) #name "_end:\n.byte 0\n.text\n");
#define BMP(n) EMBED(bmp_##n, "assets/charging/" #n "_charger_frame.bmp.gz")
#define PNG(n) EMBED(png_##n, "assets/charging/battery_" #n ".png")
BMP(0) BMP(1) BMP(2) BMP(3) BMP(4) BMP(5) EMBED(bmp_low, "assets/charging/battery_low.bmp.gz")
PNG(0) PNG(1) PNG(2) PNG(3) PNG(4) PNG(5) PNG(charge) PNG(fail)
EMBED(clove_sh, "assets/Clove.sh")
