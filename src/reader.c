/* Minimal EPUB reader. MuPDF does the layout; this file is the interface. */
#include "app.h"
#include "look.h"
#include <mupdf/fitz.h>
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

enum { FOOT = 10, CACHE = 4, MAX_BOOKS = 500, MAX_FONTS = 16, HISTORY = 32, ROWS = 5, TOC_ROWS = 6, MENU_ROWS = 6 };
enum { S_LIBRARY, S_READ, S_MENU, S_TOC, S_LINKS, S_MESSAGE };
enum { M_CONTENTS, M_SIZE, M_MARGIN, M_SPACING, M_FONT, M_THEME, M_LIGHT, M_LIBRARY, M_COUNT };

static const char *MARGINS[] = { "Narrow", "Medium", "Wide" };
static const int MARGIN_PX[] = { 16, 32, 54 };
static const char *SPACINGS[] = { "Book", "Tight", "Normal", "Loose" };
static const char *SPACING_CSS[] = { "", "1.25", "1.5", "1.8" };

typedef struct { int size, margin, spacing, font, theme, light, clock; } Settings;
typedef struct { char *path, *key, *title, *author; int chapter, page, pages, permille, order; unsigned layout; } Book;
typedef struct { char *title, *uri; int depth, chapter; } Toc;
typedef struct { fz_location loc; fz_pixmap *pix; unsigned used; } Cached;
typedef struct { fz_rect r; char *uri; } Link;

struct App {
    Host host; Ui ui; Settings s;
    Book books[MAX_BOOKS]; int nbooks, sel, top;
    char *fonts[MAX_FONTS]; int nfonts;                   /* file names, shown without extension */
    int screen, after_message; char message[256];
    fz_document *doc; Book *book; fz_location loc; int chapters, *counts;
    Toc *toc; int ntoc, tocsel;
    Cached cache[CACHE];
    Link *links; int nlinks, link;
    fz_location history[HISTORY]; int nhistory;
    int menu; Settings before; uint8_t cover[CW * CH * 3]; const Book *cover_of; int has_cover;
    pid_t counter; int pipe; unsigned layout; int strip;             /* strip: the pages leave room for the button strip */
    fz_location linked, was, now; unsigned was_layout; int guess;                 /* linked: the page whose links are known; was, now: the place before and after the strip changed */
    int dirty;
};

/* ---------- helpers ---------- */
static char *dup_clean(const char *s) { char *d = strdup(s ? s : ""); for (char *p = d; *p; p++) if ((unsigned char)*p < 32) *p = ' '; return d; }
static const Theme *theme(App *a) { /* of the pages; everything around them has the look of the other apps */ return &THEMES[a->s.theme]; }

static void present(App *a) { a->host.present(a->ui.pix->samples, a->ui.pix->stride); }

/* ---------- saved state ---------- */
static void save_settings(App *a) {
    char b[1200]; Settings *s = &a->s;
    snprintf(b, sizeof b, "size=%d\nmargin=%d\nspacing=%d\nfont=%s\ntheme=%d\nlight=%d\nclock=%d\n", s->size, s->margin, s->spacing,
        s->font == 0 ? "Book" : s->font == 1 ? "Serif" : s->font == 2 ? "Sans" : a->fonts[s->font - 3], s->theme, s->light, s->clock);
    write_file(a->host.state, "settings.txt", b);
}
static void save_book(App *a, Book *b) {
    size_t cap = 4096 + strlen(b->title) + strlen(b->author) + (b == a->book ? a->chapters * 8 : 0); char *o = malloc(cap);
    int n = snprintf(o, cap, "title=%s\nauthor=%s\nchapter=%d\npage=%d\npages=%d\npermille=%d\norder=%d\nlayout=%u\n",
        b->title, b->author, b->chapter, b->page, b->pages, b->permille, b->order, b->layout);
    if (b == a->book && a->counts) {
        int all = 1; for (int i = 0; i < a->chapters; i++) all &= a->counts[i] > 0;
        if (all) { n += snprintf(o + n, cap - n, "counts="); for (int i = 0; i < a->chapters; i++) n += snprintf(o + n, cap - n, "%d ", a->counts[i]); snprintf(o + n, cap - n, "\n"); }
    }
    write_file(a->host.state, b->key, o); free(o);
}

/* ---------- styles ---------- */
static unsigned layout_id(App *a) {
    char b[600]; snprintf(b, sizeof b, "%s %d %d %d %s", a->strip ? "v3" : "v2", a->s.size, a->s.margin, a->s.spacing,
        a->s.font == 0 ? "b" : a->s.font == 1 ? "s" : a->s.font == 2 ? "n" : a->fonts[a->s.font - 3]);
    return hash(b, 2166136261u);
}
static void style(App *a, fz_context *ctx, fz_document *doc) {
    char css[1200]; int m = MARGIN_PX[a->s.margin];
    int n = snprintf(css, sizeof css, "@page{margin:%dpt %dpt %dpt %dpt}html,body{margin:0 !important;padding:0 !important}"
        "a:link{color:#9a5a20;text-decoration:none}h1{font-size:1.5em}h2{font-size:1.3em}h3{font-size:1.15em}", m > 28 ? 28 : m, m, 12, m);
    if (a->s.spacing) n += snprintf(css + n, sizeof css - n, "*{line-height:%s !important}", SPACING_CSS[a->s.spacing]);
    if (a->s.font) { const char *f = a->s.font == 1 ? "serif" : a->s.font == 2 ? "sans-serif" : a->fonts[a->s.font - 3];
        snprintf(css + n, sizeof css - n, "*{font-family:\"%s\" !important}", f); }
    fz_style_document(ctx, doc, 1, css);
    fz_layout_document(ctx, doc, W, (a->strip ? STRIP - 4 : H) - FOOT, a->s.size);
}
static App *font_app;
static fz_font *load_font(fz_context *ctx, const char *name, int bold, int italic, int exact) {
    (void)italic; (void)exact; fz_font *ui = ui_font(ctx, name, bold); if (ui) return ui;
    for (int i = 0; font_app && i < font_app->nfonts; i++) if (!strcmp(font_app->fonts[i], name)) {
        char p[1100]; snprintf(p, sizeof p, "%s/%s", font_app->host.fonts, name); fz_font *f = NULL;
        fz_try(ctx) f = fz_new_font_from_file(ctx, NULL, p, 0, 0);
        fz_catch(ctx) fz_report_error(ctx);
        return f;
    }
    return NULL;
}
static fz_context *new_context(size_t store) {
    fz_context *ctx = fz_new_context(NULL, NULL, store); if (!ctx) return NULL;
    fz_try(ctx) { fz_register_document_handlers(ctx); fz_install_load_system_font_funcs(ctx, load_font, NULL, load_fallback); }
    fz_catch(ctx) { fz_drop_context(ctx); return NULL; }
    return ctx;
}

/* ---------- whole-book page counts, worked out in a second process so page turns never wait ---------- */
static void stop_counter(App *a) {
    if (a->counter > 0) { kill(a->counter, SIGKILL); waitpid(a->counter, NULL, 0); }
    if (a->pipe >= 0) close(a->pipe);
    a->counter = 0; a->pipe = -1;
}
static void start_counter(App *a) {
    stop_counter(a); int all = 1; for (int i = 0; i < a->chapters; i++) all &= a->counts[i] > 0;
    if (all) return;
    int fd[2]; if (pipe(fd)) return;
    pid_t p = fork();
    if (p == 0) {
        close(fd[0]); if (nice(8)) {}
        signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
        fz_context *ctx = new_context(12 << 20); if (!ctx) _exit(1);
        fz_try(ctx) {
            fz_document *doc = fz_open_document(ctx, a->book->path); style(a, ctx, doc);
            for (int i = 0; i < a->chapters; i++) if (a->counts[i] <= 0) {
                int m[2] = { i, 1 };
                fz_try(ctx) m[1] = fz_count_chapter_pages(ctx, doc, i);
                fz_catch(ctx) fz_report_error(ctx);
                if (m[1] < 1) m[1] = 1;
                if (write(fd[1], m, sizeof m) != (ssize_t)sizeof m) _exit(1);
            }
        }
        fz_catch(ctx) _exit(1);
        _exit(0);
    }
    close(fd[1]); if (p < 0) { close(fd[0]); return; }
    fcntl(fd[0], F_SETFL, O_NONBLOCK); a->counter = p; a->pipe = fd[0];
}
static int read_counter(App *a) {   /* 1 when the last chapter arrives */
    if (a->pipe < 0) return 0;
    int m[2]; ssize_t n;
    while ((n = read(a->pipe, m, sizeof m)) == (ssize_t)sizeof m) if (m[0] >= 0 && m[0] < a->chapters) a->counts[m[0]] = m[1];
    if (n == 0) { stop_counter(a); return 1; }
    return 0;
}

/* ---------- pages ---------- */
typedef struct { fz_device base; fz_rect r[24]; int n; } ImageFinder;
static void found_image(fz_context *ctx, fz_device *d, fz_image *img, fz_matrix m, float alpha, fz_color_params cp) {
    (void)ctx; (void)img; (void)alpha; (void)cp; ImageFinder *f = (ImageFinder *)d; fz_rect r = fz_transform_rect(fz_unit_rect, m);
    if (f->n < 24 && r.x1 - r.x0 > 72 && r.y1 - r.y0 > 72) f->r[f->n++] = r;
}
static void drop_cache(App *a) { for (int i = 0; i < CACHE; i++) { fz_drop_pixmap(a->ui.ctx, a->cache[i].pix); memset(&a->cache[i], 0, sizeof(Cached)); } }
static fz_pixmap *render(App *a, fz_location loc) {
    fz_context *ctx = a->ui.ctx; Cached *slot = &a->cache[0];
    for (int i = 0; i < CACHE; i++) {
        Cached *c = &a->cache[i];
        if (c->pix && c->loc.chapter == loc.chapter && c->loc.page == loc.page) { c->used = ++a->ui.tick; return c->pix; }
        if (!c->pix) slot = c; else if (slot->pix && c->used < slot->used) slot = c;
    }
    fz_page *page = NULL; fz_pixmap *pix = NULL, *keep = NULL; fz_device *dev = NULL; ImageFinder *find = NULL;
    fz_var(page); fz_var(pix); fz_var(keep); fz_var(dev); fz_var(find);
    fz_try(ctx) {
        page = fz_load_chapter_page(ctx, a->doc, loc.chapter, loc.page);
        pix = fz_new_pixmap_with_bbox(ctx, fz_device_rgb(ctx), fz_make_irect(0, 0, W, H), NULL, 0); fz_clear_pixmap_with_value(ctx, pix, 255);
        dev = fz_new_draw_device(ctx, fz_identity, pix); fz_run_page(ctx, page, dev, fz_identity, NULL); fz_close_device(ctx, dev);
        find = fz_new_derived_device(ctx, ImageFinder); find->base.fill_image = found_image; fz_run_page(ctx, page, &find->base, fz_identity, NULL); fz_close_device(ctx, &find->base);
        if (find->n) keep = fz_clone_pixmap(ctx, pix);
        fz_tint_pixmap(ctx, pix, theme(a)->ink, theme(a)->bg);
        for (int i = 0; i < find->n; i++) {   /* pictures keep their real colours in every theme */
            fz_irect r = fz_intersect_irect(fz_round_rect(find->r[i]), fz_make_irect(0, 0, W, H));
            for (int y = r.y0; y < r.y1; y++) if (r.x1 > r.x0) memcpy(pix->samples + y * pix->stride + r.x0 * 3, keep->samples + y * keep->stride + r.x0 * 3, (r.x1 - r.x0) * 3);
        }
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); if (find) fz_drop_device(ctx, &find->base); fz_drop_pixmap(ctx, keep); fz_drop_page(ctx, page); }
    fz_catch(ctx) { fz_report_error(ctx); fz_drop_pixmap(ctx, pix); return NULL; }
    fz_drop_pixmap(ctx, slot->pix); slot->pix = pix; slot->loc = loc; slot->used = ++a->ui.tick; return pix;
}
/* Saves a small cover for the home screen: the first page, if it is mostly a picture. */
static void save_cover(App *a) {
    fz_context *ctx = a->ui.ctx; fz_page *page = NULL; fz_pixmap *pix = NULL; fz_device *dev = NULL; ImageFinder *find = NULL; char p[1100]; struct stat st;
    snprintf(p, sizeof p, "%s/%s.cover", a->host.state, a->book->key); if (!stat(p, &st)) return;
    FILE *f = fopen(p, "wb"); if (!f) return;   /* stays empty when there is no cover, so this runs once per book */
    fz_var(page); fz_var(pix); fz_var(dev); fz_var(find);
    fz_try(ctx) {
        page = fz_load_chapter_page(ctx, a->doc, 0, 0); find = fz_new_derived_device(ctx, ImageFinder); find->base.fill_image = found_image;
        fz_run_page(ctx, page, &find->base, fz_identity, NULL); fz_close_device(ctx, &find->base); fz_rect r = find->n ? find->r[0] : fz_empty_rect; float w = r.x1 - r.x0, h = r.y1 - r.y0;
        if (find->n && w * h > W * H / 8) {
            float s = fz_max(CW / w, CH / h); fz_matrix m = fz_pre_translate(fz_make_matrix(s, 0, 0, s, (CW - w * s) / 2, (CH - h * s) / 2), -r.x0, -r.y0);
            pix = fz_new_pixmap(ctx, fz_device_rgb(ctx), CW, CH, NULL, 0); fz_clear_pixmap_with_value(ctx, pix, 255); dev = fz_new_draw_device(ctx, m, pix); fz_run_page(ctx, page, dev, fz_identity, NULL); fz_close_device(ctx, dev);
            for (int y = 0; y < CH; y++) fwrite(pix->samples + y * pix->stride, 3, CW, f);
        }
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); if (find) fz_drop_device(ctx, &find->base); fz_drop_pixmap(ctx, pix); fz_drop_page(ctx, page); }
    fz_catch(ctx) fz_report_error(ctx);
    fclose(f);
}
static int chapter_pages(App *a, int ch) {
    if (a->counts[ch] <= 0) {
        fz_try(a->ui.ctx) a->counts[ch] = fz_count_chapter_pages(a->ui.ctx, a->doc, ch);
        fz_catch(a->ui.ctx) fz_report_error(a->ui.ctx);
        if (a->counts[ch] < 1) a->counts[ch] = 1;
    }
    return a->counts[ch];
}
/* Page number and total. Total is 0 until every chapter has been counted. */
static int position(App *a, int *total) {
    int n = 0, before = 0, all = 1; for (int i = 0; i < a->chapters; i++) { if (i == a->loc.chapter) before = n; if (a->counts[i] <= 0) all = 0; else n += a->counts[i]; }
    *total = all ? n : 0; return before + a->loc.page + 1;
}
static int permille(App *a) {
    int total, p = position(a, &total); if (total) return total > 1 ? (p - 1) * 1000 / (total - 1) : 1000;
    if (a->guess >= 0) return a->guess;                                /* the last known value, until the pages are counted again */
    return (int)((a->loc.chapter + (a->loc.page + 1.f) / chapter_pages(a, a->loc.chapter)) * 1000 / a->chapters);
}
static int step(App *a, fz_location *l, int d) {
    if (d > 0) { if (l->page + 1 < chapter_pages(a, l->chapter)) { l->page++; return 1; } if (l->chapter + 1 < a->chapters) { l->chapter++; l->page = 0; return 1; } return 0; }
    if (l->page > 0) { l->page--; return 1; } if (l->chapter > 0) { l->chapter--; l->page = chapter_pages(a, l->chapter) - 1; return 1; } return 0;
}

/* ---------- books ---------- */
static void close_book(App *a) {
    a->cover_of = NULL;
    if (!a->doc) return;
    app_save(a); stop_counter(a); drop_cache(a);
    for (int i = 0; i < a->ntoc; i++) { free(a->toc[i].title); free(a->toc[i].uri); }
    for (int i = 0; i < a->nlinks; i++) free(a->links[i].uri);
    free(a->toc); free(a->links); free(a->counts); a->toc = NULL; a->links = NULL; a->counts = NULL; a->ntoc = a->nlinks = a->nhistory = 0;
    fz_drop_document(a->ui.ctx, a->doc); a->doc = NULL; a->book = NULL; fz_empty_store(a->ui.ctx);
}
static void add_toc(App *a, fz_outline *o, int depth) {
    for (; o; o = o->next) {
        if (o->title && o->uri) {
            char *plain = strdup(o->uri); plain[strcspn(plain, "#")] = 0; int ch = -1;
            fz_try(a->ui.ctx) ch = fz_resolve_link(a->ui.ctx, a->doc, plain, NULL, NULL).chapter;
            fz_catch(a->ui.ctx) fz_report_error(a->ui.ctx);
            free(plain); a->toc = realloc(a->toc, (a->ntoc + 1) * sizeof(Toc));
            a->toc[a->ntoc++] = (Toc){ dup_clean(o->title), strdup(o->uri), depth, ch };
        }
        if (o->down) add_toc(a, o->down, depth + 1);
    }
}
static void say(App *a, const char *m, int after) { snprintf(a->message, sizeof a->message, "%s", m); a->screen = S_MESSAGE; a->after_message = after; }
static void draw(App *a); static void relayout(App *a);
static int open_book(App *a, Book *b) {
    fz_context *ctx = a->ui.ctx; fz_outline *o = NULL; int ok = 1; fz_var(o); fz_var(ok);
    say(a, "Opening\xE2\x80\xA6", S_LIBRARY); draw(a);
    fz_try(ctx) {
        a->strip = !strip_shown; if (b->layout != layout_id(a)) a->strip = strip_shown;      /* open at the page height the place was saved with */
        a->doc = fz_open_document(ctx, b->path); style(a, ctx, a->doc);
        a->chapters = fz_count_chapters(ctx, a->doc); if (a->chapters < 1) fz_throw(ctx, FZ_ERROR_FORMAT, "no chapters");
    }
    fz_catch(ctx) { fz_report_error(ctx); ok = 0; }
    if (!ok) { fz_drop_document(ctx, a->doc); a->doc = NULL; say(a, "This book can't be opened.\nIt may be damaged or copy-protected.", S_LIBRARY); return 0; }
    a->guess = b->order ? b->permille : -1; a->book = b; a->counts = calloc(a->chapters, sizeof(int)); a->layout = layout_id(a);
    if (b->layout == a->layout) {
        char *s = read_file(a->host.state, b->key), *c = s ? str(s, "counts") : strdup(""), *p = c; int i = 0;
        for (; i < a->chapters && *p; i++) a->counts[i] = (int)strtol(p, &p, 10);
        if (i < a->chapters) memset(a->counts, 0, a->chapters * sizeof(int));
        free(c); free(s);
    }
    fz_try(ctx) { o = fz_load_outline(ctx, a->doc); add_toc(a, o, 0); }
    fz_always(ctx) fz_drop_outline(ctx, o);
    fz_catch(ctx) fz_report_error(ctx);
    a->loc.chapter = clamp(b->chapter, 0, a->chapters - 1); int n = chapter_pages(a, a->loc.chapter);
    a->loc.page = clamp(b->layout == a->layout || b->pages < 1 ? b->page : (int)((b->page + .5f) * n / b->pages), 0, n - 1);
    b->order = ++a->s.clock; a->screen = S_READ; save_cover(a); a->was_layout = 0; a->linked.chapter = -1; if (a->strip != strip_shown) { a->strip = strip_shown; relayout(a); } else { start_counter(a); app_save(a); } return 1;
}
static void relayout(App *a) {
    if (a->layout == layout_id(a)) return;
    fz_context *ctx = a->ui.ctx; stop_counter(a); drop_cache(a); a->linked.chapter = -1; a->guess = permille(a); int keep = a->nhistory < 4 ? a->nhistory : 4; fz_bookmark back[4]; memmove(a->history, a->history + a->nhistory - keep, keep * sizeof *a->history); a->nhistory = 0; fz_var(keep);
    int page = a->loc.page, pages = chapter_pages(a, a->loc.chapter); fz_location to = { -1, -1 }; fz_var(to);
    fz_try(ctx) { fz_bookmark m = fz_make_bookmark(ctx, a->doc, a->loc); for (int i = 0; i < keep; i++) back[i] = fz_make_bookmark(ctx, a->doc, a->history[i]);
        style(a, ctx, a->doc); to = fz_lookup_bookmark(ctx, a->doc, m); for (int i = 0; i < keep; i++) { fz_location h = fz_lookup_bookmark(ctx, a->doc, back[i]); if (h.chapter >= 0) a->history[a->nhistory++] = h; } }
    fz_catch(ctx) fz_report_error(ctx);
    memset(a->counts, 0, a->chapters * sizeof(int)); a->layout = layout_id(a);
    int n = chapter_pages(a, a->loc.chapter);
    a->loc.page = clamp(to.chapter == a->loc.chapter ? to.page : (int)((page + .5f) * n / pages), 0, n - 1);
    start_counter(a); app_save(a);
}
/* SELECT: pages get shorter or longer. Pressing it again without turning a page returns to exactly the same place. */
static void toggle_strip(App *a) {
    strip_toggle(); if (!a->doc) return;
    fz_location from = a->loc; unsigned old = a->layout; draw(a); a->strip = strip_shown; relayout(a); save_settings(a);
    if (a->was_layout == a->layout && from.chapter == a->now.chapter && from.page == a->now.page) { a->loc = a->was; app_save(a); }
    a->was = from; a->was_layout = old; a->now = a->loc; if (a->screen == S_LINKS) a->screen = S_READ;
}
static int has_letters(const char *s) { for (; *s; s++) if (isalnum((unsigned char)*s) || (unsigned char)*s >= 0xC3) return 1; return 0; }
static void trim(char *s) { size_t n = strlen(s); while (n && strchr(" -_", s[n-1])) s[--n] = 0; }
/* "Title - Author (site names).epub" -> title and author */
static void name_from_file(const char *file, char *t, size_t nt, char *w, size_t nw) {
    snprintf(t, nt, "%s", file); if (strlen(t) > 5 && !strcasecmp(t + strlen(t) - 5, ".epub")) t[strlen(t) - 5] = 0;
    char *site = strcasestr(t, "z-lib"); if (site) { while (site > t && *site != '(') site--; if (*site == '(') *site = 0; }
    trim(t); char *dash = NULL; for (char *p = t; (p = strstr(p, " - ")); p += 3) dash = p;
    if (dash) { if (strncmp(t, dash + 3, dash - t) && !*w) snprintf(w, nw, "%s", dash + 3); *dash = 0; trim(t); }
}
static int by_recent(const void *x, const void *y) { const Book *a = x, *b = y; return a->order != b->order ? b->order - a->order : strcasecmp(a->title, b->title); }
static void scan(App *a) {
    DIR *d = opendir(a->host.books); struct dirent *e; if (!d) return;
    while ((e = readdir(d)) && a->nbooks < MAX_BOOKS) {
        if (!has_ext(e->d_name, ".epub")) continue;
        Book *b = &a->books[a->nbooks++]; char p[1400]; snprintf(p, sizeof p, "%s/%s", a->host.books, e->d_name); b->path = strdup(p);
        snprintf(p, sizeof p, "book-%08x.txt", hash(e->d_name, 2166136261u)); b->key = strdup(p);
        char *s = read_file(a->host.state, b->key);
        if (s) {
            b->title = str(s, "title"); b->author = str(s, "author"); b->chapter = num(s, "chapter", 0); b->page = num(s, "page", 0); b->pages = num(s, "pages", 0);
            b->permille = num(s, "permille", 0); b->order = num(s, "order", 0); b->layout = (unsigned)num(s, "layout", 0); free(s);
            if (*b->title) continue;
            free(b->title); free(b->author);
        }
        char t[512] = "", w[256] = ""; fz_document *doc = NULL; fz_var(doc);
        say(a, "Adding new books\xE2\x80\xA6", S_LIBRARY); draw(a);
        fz_try(a->ui.ctx) { doc = fz_open_document(a->ui.ctx, b->path); fz_lookup_metadata(a->ui.ctx, doc, FZ_META_INFO_TITLE, t, sizeof t); fz_lookup_metadata(a->ui.ctx, doc, FZ_META_INFO_AUTHOR, w, sizeof w); }
        fz_always(a->ui.ctx) fz_drop_document(a->ui.ctx, doc);
        fz_catch(a->ui.ctx) fz_report_error(a->ui.ctx);
        if (!strcasecmp(w, "unknown") || !has_letters(w)) w[0] = 0;
        if (!has_letters(t) || !strcasecmp(t, "unknown")) name_from_file(e->d_name, t, sizeof t, w, sizeof w);
        b->title = dup_clean(t); b->author = dup_clean(w); save_book(a, b);
    }
    closedir(d); qsort(a->books, a->nbooks, sizeof(Book), by_recent);
}

/* ---------- screens ---------- */
static const char *font_name(App *a, char *b, size_t n) {
    if (a->s.font < 3) return a->s.font == 0 ? "Book" : a->s.font == 1 ? "Serif" : "Sans";
    snprintf(b, n, "%s", a->fonts[a->s.font - 3]); char *dot = strrchr(b, '.'); if (dot) *dot = 0; return b;
}
static int find_links(App *a);
static void draw_page(App *a) {
    const Theme *t = theme(a); fz_pixmap *p = render(a, a->loc);
    if (p) memcpy(a->ui.pix->samples, p->samples, (size_t)H * p->stride);
    else { fill(&a->ui, 0, 0, W, H, t->bg); text(&a->ui, "This page can't be shown", 40, 220, W - 80, ROW, t->dim, CENTER); }
    if (!strip_shown) { fill(&a->ui, 0, H - 2, W, 2, t->panel); fill(&a->ui, 0, H - 2, permille(a) * W / 1000, 2, t->accent); return; }
    char b[120]; if (a->linked.chapter != a->loc.chapter || a->linked.page != a->loc.page) find_links(a);
    if (a->screen == S_LINKS) snprintf(b, sizeof b, "+ Choose link|A Follow|B Back"); else snprintf(b, sizeof b, "+ Page|B %s|S Menu|Y Contents%s|T Hide", a->nhistory ? "Back" : "Books", a->nlinks ? "|X Links" : "");
    fill(&a->ui, 0, STRIP, W, H - STRIP, t->bg); buttons_in(&a->ui, b, NULL, t->dim, t->dim, t->panel); fill(&a->ui, 0, STRIP, W, 2, t->panel); fill(&a->ui, 0, STRIP, permille(a) * W / 1000, 2, t->accent);
}
static void draw_library(App *a) {
    char b[64]; ground(&a->ui); if (!a->nbooks) { empty(&a->ui, I_BOOK, "No books yet", "Copy EPUB files into the Books folder on the card."); buttons(&a->ui, "B Home|T Hide", NULL); return; }
    title_battery(&a->ui, "Books", a->host.battery());
    int card = a->books[0].order > 0, rows = ROWS;   /* the book being read is shown large, with its cover */
    if (a->sel < a->top) a->top = a->sel;
    if (card && a->top == 0) rows = ROWS - 1;
    if (a->sel >= a->top + rows) { rows = ROWS; a->top = a->sel - ROWS + 1; if (a->top == 0) a->top = 1; }
    if (a->top == 1 && card && a->sel < ROWS - 1) { a->top = 0; rows = ROWS - 1; }
    for (int i = 0; i < rows && a->top + i < a->nbooks; i++) {
        Book *k = &a->books[a->top + i]; int on = a->top + i == a->sel, y = 80 + i * 70; float done = clamp(k->permille, 0, 1000) / 1000.f; b[0] = 0;
        if (k->order) { if (k->permille >= 1000) snprintf(b, sizeof b, "Finished"); else snprintf(b, sizeof b, "%d%%", k->permille / 10); }
        if (card && a->top == 0) {
            if (i == 0) {
                if (a->cover_of != k) { char p[1100]; snprintf(p, sizeof p, "%s/%s.cover", a->host.state, k->key); FILE *f = fopen(p, "rb"); a->cover_of = k; a->has_cover = f && fread(a->cover, 1, sizeof a->cover, f) == sizeof a->cover; if (f) fclose(f); }
                int ink = on ? look->on : look->ink, dim = on ? look->on : look->dim; if (on) pill(&a->ui, 74, 140);
                draw_cover(&a->ui, a->has_cover ? a->cover : NULL, MARGIN, 86); if (!a->has_cover) icon(&a->ui, I_BOOK, MARGIN + (CW - GLYPH) / 2, 86 + (CH - GLYPH) / 2, GLYPH, look->icon);
                text(&a->ui, "Continue reading", 142, 84, 340, LABEL, dim, LEFT); text(&a->ui, b, 484, 84, 108, LABEL, dim, RIGHT); text(&a->ui, k->title, 142, 108, 450, TITLE, ink, LEFT | BOLD); text(&a->ui, k->author, 142, 150, 450, LABEL, dim, LEFT);
                fill(&a->ui, 142, 190, 450, 3, on ? look->dim : look->line); fill(&a->ui, 142, 190, (int)(450 * done), 3, ink); continue;
            }
            y = 226 + (i - 1) * 68;
        }
        row(&a->ui, y, ROW_2, on, NULL, k->title, k->author, b);
    }
    scroll_mark(&a->ui, 80, 338, a->top, rows, a->nbooks); buttons(&a->ui, a->nbooks > ROWS ? "+ Choose|A Read|B Home|LR Page|T Hide" : "+ Choose|A Read|B Home|T Hide", NULL);
}
static int toc_here(App *a) { int n = 0; for (int i = 0; i < a->ntoc; i++) if (a->toc[i].chapter >= 0 && a->toc[i].chapter <= a->loc.chapter) n = i; return n; }
static void draw_toc(App *a) {
    ground(&a->ui); title_battery(&a->ui, "Contents", a->host.battery());
    if (!a->ntoc) { text(&a->ui, "This book has no table of contents", MARGIN, 84, W - 2 * MARGIN, ROW, look->dim, LEFT); buttons(&a->ui, "B Back|T Hide", NULL); return; }
    int top = clamp(a->tocsel - TOC_ROWS / 2, 0, a->ntoc > TOC_ROWS ? a->ntoc - TOC_ROWS : 0), here = toc_here(a);
    for (int i = 0; i < TOC_ROWS && top + i < a->ntoc; i++) {
        Toc *c = &a->toc[top + i]; int y = 80 + i * 58, in = clamp(c->depth, 0, 4) * 24, on = top + i == a->tocsel, color = on ? look->on : look->ink; if (on) pill(&a->ui, y, ROW_1);
        if (top + i == here) { icon(&a->ui, I_BOOK, MARGIN + in - 2, y + 16, 22, color); in += 28; }
        text(&a->ui, c->title, MARGIN + in, y + 12, W - 2 * MARGIN - in, ROW, color, LEFT);
    }
    scroll_mark(&a->ui, 80, TOC_ROWS * 58 - 8, top, TOC_ROWS, a->ntoc); buttons(&a->ui, a->ntoc > TOC_ROWS ? "+ Choose|A Open|B Back|LR Page|T Hide" : "+ Choose|A Open|B Back|T Hide", NULL);
}
static void draw_menu(App *a) {
    static const char *L[] = { "Contents", "Text size", "Margins", "Line spacing", "Font", "Page theme", "Brightness", "Back to books" };
    char b[300], f[256]; int total, p = position(a, &total); ground(&a->ui); title_battery(&a->ui, a->book->title, a->host.battery());
    if (total) snprintf(b, sizeof b, "Page %d of %d", p, total); else snprintf(b, sizeof b, "Page %d of %d in this chapter", a->loc.page + 1, chapter_pages(a, a->loc.chapter));
    text(&a->ui, b, MARGIN, 62, W - 2 * MARGIN, LABEL, look->dim, LEFT); int top = clamp(a->menu - MENU_ROWS + 1, 0, M_COUNT - MENU_ROWS);
    for (int i = top; i < top + MENU_ROWS; i++) {
        int y = 98 + (i - top) * 55, on = i == a->menu; b[0] = 0;
        if (i == M_SIZE) snprintf(b, sizeof b, "%d", a->s.size);
        if (i == M_MARGIN) snprintf(b, sizeof b, "%s", MARGINS[a->s.margin]);
        if (i == M_SPACING) snprintf(b, sizeof b, "%s", SPACINGS[a->s.spacing]);
        if (i == M_FONT) snprintf(b, sizeof b, "%s", font_name(a, f, sizeof f));
        if (i == M_THEME) snprintf(b, sizeof b, "%s", theme(a)->name);
        if (i == M_LIGHT) snprintf(b, sizeof b, "%d", a->s.light);
        row(&a->ui, y, ROW_1, on, NULL, L[i], NULL, b);
        if (i == M_THEME) { round_fill(&a->ui, 492, y + 7, 36, 36, 18, 0x909090); round_fill(&a->ui, 493.5f, y + 8.5f, 33, 33, 16.5f, theme(a)->bg); text(&a->ui, "A", 492, y + 14, 36, LABEL, theme(a)->ink, CENTER | BOLD); }   /* a sample */
    }
    scroll_mark(&a->ui, 98, MENU_ROWS * 55 - 5, top, MENU_ROWS, M_COUNT); buttons(&a->ui, a->menu == M_CONTENTS ? "^ Choose|A Open|B Back|T Hide" : a->menu == M_LIBRARY ? "^ Choose|A Close book|B Back|T Hide" : "^ Choose|<A Change|B Back|T Hide", NULL);
}
static void draw(App *a) {
    const Theme *t = theme(a);
    if (a->screen == S_LIBRARY) draw_library(a);
    else if (a->screen == S_MESSAGE) { ground(&a->ui); int wait = !strchr(a->message, '.'); if (wait) text(&a->ui, a->message, MARGIN, 200, W - 2 * MARGIN, ROW, look->ink, CENTER); else { lines(&a->ui, a->message, 190, ROW, look->ink); buttons(&a->ui, "A Back", NULL); } }
    else if (a->screen == S_TOC) draw_toc(a);
    else if (a->screen == S_MENU) draw_menu(a);
    else {
        draw_page(a);
        if (a->screen == S_LINKS) for (int i = 0; i < a->nlinks; i++) if (!strcmp(a->links[i].uri, a->links[a->link].uri)) {
            fz_rect r = a->links[i].r; fill(&a->ui, (int)r.x0 - 2, (int)r.y1, (int)(r.x1 - r.x0) + 4, 3, t->accent); fill(&a->ui, (int)r.x0 - 2, (int)r.y0 - 2, (int)(r.x1 - r.x0) + 4, 2, t->accent);
            fill(&a->ui, (int)r.x0 - 4, (int)r.y0 - 2, 2, (int)(r.y1 - r.y0) + 5, t->accent); fill(&a->ui, (int)r.x1 + 2, (int)r.y0 - 2, 2, (int)(r.y1 - r.y0) + 5, t->accent);
        }
    }
    present(a);
}

/* ---------- actions ---------- */
static int find_links(App *a) {
    fz_context *ctx = a->ui.ctx; fz_page *page = NULL; fz_link *all = NULL; fz_var(page); fz_var(all);
    for (int i = 0; i < a->nlinks; i++) free(a->links[i].uri);
    a->nlinks = 0; a->link = 0; a->linked = a->loc;
    fz_try(ctx) {
        page = fz_load_chapter_page(ctx, a->doc, a->loc.chapter, a->loc.page); all = fz_load_links(ctx, page);
        for (fz_link *l = all; l; l = l->next) if (l->uri && !fz_is_external_link(ctx, l->uri)) {
            a->links = realloc(a->links, (a->nlinks + 1) * sizeof(Link)); a->links[a->nlinks++] = (Link){ l->rect, strdup(l->uri) };
        }
    }
    fz_always(ctx) { fz_drop_link(ctx, all); fz_drop_page(ctx, page); }
    fz_catch(ctx) fz_report_error(ctx);
    for (int i = 1; i < a->nlinks; i++) for (int j = i; j > 0; j--) {   /* reading order */
        fz_rect p = a->links[j-1].r, q = a->links[j].r; if (p.y0 < q.y0 - 4 || (p.y0 < q.y0 + 4 && p.x0 <= q.x0)) break;
        Link x = a->links[j]; a->links[j] = a->links[j-1]; a->links[j-1] = x;
    }
    return a->nlinks;
}
static void go(App *a, const char *uri) {
    fz_location to = { -1, -1 }; fz_var(to);
    fz_try(a->ui.ctx) to = fz_resolve_link(a->ui.ctx, a->doc, uri, NULL, NULL);
    fz_catch(a->ui.ctx) fz_report_error(a->ui.ctx);
    a->screen = S_READ; if (to.chapter < 0 || to.chapter >= a->chapters) return;
    if (a->nhistory == HISTORY) memmove(a->history, a->history + 1, --a->nhistory * sizeof *a->history);
    a->history[a->nhistory++] = a->loc; a->loc.chapter = to.chapter; a->loc.page = clamp(to.page, 0, chapter_pages(a, to.chapter) - 1);
}
static void next_link(App *a, int d) { int s = a->link; do a->link = (a->link + d + a->nlinks) % a->nlinks; while (a->link != s && !strcmp(a->links[a->link].uri, a->links[s].uri)); }
static void leave_menu(App *a, int screen) {
    if (a->layout != layout_id(a)) { fill(&a->ui, 0, 0, W, H, theme(a)->bg); text(&a->ui, "Updating the page\xE2\x80\xA6", 30, 220, W - 60, ROW, theme(a)->dim, CENTER); present(a); }
    relayout(a); save_settings(a); a->screen = screen;
}
static void menu_change(App *a, int d) {
    Settings *s = &a->s;
    if (a->menu == M_SIZE) s->size = clamp(s->size + d * 2, 14, 48);
    if (a->menu == M_MARGIN) s->margin = clamp(s->margin + d, 0, 2);
    if (a->menu == M_SPACING) s->spacing = clamp(s->spacing + d, 0, 3);
    if (a->menu == M_FONT) s->font = (s->font + d + 3 + a->nfonts) % (3 + a->nfonts);
    if (a->menu == M_THEME) { s->theme = (s->theme + d + NTHEMES) % NTHEMES; drop_cache(a); }
    if (a->menu == M_LIGHT) { s->light = clamp(s->light + d, 1, 10); a->host.brightness(s->light); }
}
int app_key(App *a, unsigned k) {
    if (k == K_MENU) { app_save(a); return 0; }
    if (k == K_SELECT) { if (a->screen != S_MESSAGE) toggle_strip(a); draw(a); return 1; }
    switch (a->screen) {
    case S_MESSAGE: a->screen = a->after_message; break;
    case S_LIBRARY:
        if (k == K_B) { app_save(a); return 0; }
        if (!a->nbooks) break;
        if (k == K_UP) a->sel = (a->sel + a->nbooks - 1) % a->nbooks;
        if (k == K_DOWN) a->sel = (a->sel + 1) % a->nbooks;
        if (k == K_L || k == K_LEFT) a->sel = clamp(a->sel - ROWS, 0, a->nbooks - 1);
        if (k == K_R || k == K_RIGHT) a->sel = clamp(a->sel + ROWS, 0, a->nbooks - 1);
        if (k == K_A) open_book(a, &a->books[a->sel]);
        break;
    case S_READ:
        if (k & (K_RIGHT | K_DOWN | K_R | K_A)) { if (step(a, &a->loc, 1)) a->dirty = 1; }
        else if (k & (K_LEFT | K_UP | K_L)) { if (step(a, &a->loc, -1)) a->dirty = 1; }
        else if (k == K_R2) { if (a->loc.chapter + 1 < a->chapters) { a->loc.chapter++; a->loc.page = 0; } }
        else if (k == K_L2) { if (a->loc.page) a->loc.page = 0; else if (a->loc.chapter) a->loc.chapter--; }
        else if (k == K_X) { if (find_links(a)) a->screen = S_LINKS; else return 1; }
        else if (k == K_START) { a->screen = S_MENU; a->menu = 0; }
        else if (k == K_Y) { a->screen = S_TOC; a->tocsel = toc_here(a); }
        else if (k == K_B) {
            if (a->nhistory) a->loc = a->history[--a->nhistory];
            else { Book b = *a->book; close_book(a); qsort(a->books, a->nbooks, sizeof(Book), by_recent); a->sel = 0; for (int i = 0; i < a->nbooks; i++) if (a->books[i].path == b.path) a->sel = i; a->screen = S_LIBRARY; }
        }
        break;
    case S_LINKS:
        if (k & (K_RIGHT | K_DOWN | K_X)) next_link(a, 1);
        else if (k & (K_LEFT | K_UP)) next_link(a, -1);
        else if (k == K_A) go(a, a->links[a->link].uri);
        else a->screen = S_READ;
        break;
    case S_TOC:
        if (k == K_B || k == K_Y || k == K_START) { a->screen = S_READ; break; }
        if (!a->ntoc) break;
        if (k == K_UP) a->tocsel = (a->tocsel + a->ntoc - 1) % a->ntoc;
        if (k == K_DOWN) a->tocsel = (a->tocsel + 1) % a->ntoc;
        if (k == K_L || k == K_LEFT) a->tocsel = clamp(a->tocsel - TOC_ROWS, 0, a->ntoc - 1);
        if (k == K_R || k == K_RIGHT) a->tocsel = clamp(a->tocsel + TOC_ROWS, 0, a->ntoc - 1);
        if (k == K_A) go(a, a->toc[a->tocsel].uri);
        break;
    case S_MENU:
        if (k == K_UP) a->menu = (a->menu + M_COUNT - 1) % M_COUNT;
        if (k == K_DOWN) a->menu = (a->menu + 1) % M_COUNT;
        if (k == K_LEFT) menu_change(a, -1);
        if (k == K_RIGHT) menu_change(a, 1);
        if (k == K_B || k == K_START) leave_menu(a, S_READ);
        if (k == K_A) {
            if (a->menu == M_CONTENTS) { leave_menu(a, S_TOC); a->tocsel = toc_here(a); }
            else if (a->menu == M_LIBRARY) { leave_menu(a, S_READ); a->nhistory = 0; return app_key(a, K_B); }
            else menu_change(a, 1);
        }
        break;
    }
    draw(a); return 1;
}
int app_idle(App *a) {
    if (!a->doc) return 0;
    if (read_counter(a)) { app_save(a); if (a->screen == S_READ || a->screen == S_MENU) draw(a); }
    if (a->screen == S_READ) { fz_location n = a->loc; if (step(a, &n, 1)) render(a, n); }   /* next page ready in advance */
    if (a->dirty && ++a->dirty > 6) app_save(a);
    return a->pipe >= 0 || a->dirty;
}
void app_save(App *a) {
    a->dirty = 0; save_settings(a); if (!a->doc) return;
    Book *b = a->book; b->chapter = a->loc.chapter; b->page = a->loc.page; b->pages = chapter_pages(a, a->loc.chapter); b->permille = permille(a); b->layout = a->layout; save_book(a, b);
}
App *app_new(const Host *host) {
    App *a = calloc(1, sizeof *a); a->host = *host; a->pipe = -1; font_app = a; mkdir(host->state, 0755); look_open(host->state); mkdir(host->books, 0755);
    a->ui.ctx = new_context(40 << 20); if (!a->ui.ctx) { free(a); return NULL; }
    fz_try(a->ui.ctx) a->ui.pix = fz_new_pixmap(a->ui.ctx, fz_device_rgb(a->ui.ctx), W, H, NULL, 0);
    fz_catch(a->ui.ctx) { fz_drop_context(a->ui.ctx); free(a); return NULL; }
    DIR *d = opendir(host->fonts); struct dirent *e;
    if (d) { while ((e = readdir(d)) && a->nfonts < MAX_FONTS) if ((has_ext(e->d_name, ".ttf") || has_ext(e->d_name, ".otf")) && !strpbrk(e->d_name, "\"\\")) a->fonts[a->nfonts++] = strdup(e->d_name); closedir(d); }
    char *s = read_file(a->host.state, "settings.txt"); const char *z = s ? s : ""; char *f = str(z, "font");
    a->s = (Settings){ clamp(num(z, "size", 26), 14, 48), clamp(num(z, "margin", 1), 0, 2), clamp(num(z, "spacing", 0), 0, 3), 0, clamp(num(z, "theme", 0), 0, NTHEMES - 1), clamp(num(z, "light", 5), 1, 10), num(z, "clock", 0) };
    if (!strcmp(f, "Serif")) a->s.font = 1; else if (!strcmp(f, "Sans")) a->s.font = 2; else for (int i = 0; i < a->nfonts; i++) if (!strcmp(f, a->fonts[i])) a->s.font = i + 3;
    if (s) host->brightness(a->s.light);
    free(f); free(s); scan(a); a->screen = S_LIBRARY;
    if (host->open) for (int i = 0; i < a->nbooks; i++) if (!strcmp(a->books[i].key, host->open)) { a->sel = i; open_book(a, &a->books[i]); break; }
    draw(a); return a;
}
int app_exit_code(App *a) { (void)a; return 0; }
void app_free(App *a) {
    close_book(a); for (int i = 0; i < a->nbooks; i++) { free(a->books[i].path); free(a->books[i].key); free(a->books[i].title); free(a->books[i].author); }
    for (int i = 0; i < a->nfonts; i++) free(a->fonts[i]);
    ui_free(&a->ui); font_app = NULL; fz_drop_context(a->ui.ctx); free(a);
}
