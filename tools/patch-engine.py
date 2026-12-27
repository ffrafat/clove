"""Fixes MuPDF 1.28.7 for Bengali. Run inside the MuPDF source folder; safe to run again."""
FIXES = [
 # Fonts without OpenType tables (the default Latin ones) get no width for spaces and digits when shaped as part of
 # Bengali text, so words run together. Measure them directly, as MuPDF already does for Latin text.
 ("source/html/html-layout.c", "if (walker->script <= 3 && !walker->rtl", "if (!walker->rtl"),
 # Titles and authors lost letters such as U+09A0: the byte 0xA0 is a no-break space in Latin-1 but part of a letter in UTF-8.
 ("source/html/epub-doc.c", "if (c <= 32 || c == 127 || (unsigned char)c == 160)", "if ((unsigned char)c <= 32 || c == 127)"),
 # One fallback font per script was kept, whatever the style, so one bold word made all Bengali bold.
 ("source/fitz/font.c", "\tif (serif)\n\t\tfontp = &ctx->font->fallback[index].serif;",
  "\tif (script == UCDN_SCRIPT_BENGALI && (bold || italic))\n\t\tindex = 250 + !!bold + 2 * !!italic; /* unused slots */\n\n\tif (serif)\n\t\tfontp = &ctx->font->fallback[index].serif;"),
]
for path, old, new in FIXES:
    s = open(path).read()
    if new in s: continue
    assert s.count(old) == 1, "MuPDF changed, check this fix: " + path
    open(path, "w").write(s.replace(old, new)); print("fixed", path)
