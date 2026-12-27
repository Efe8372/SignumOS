#include "fb_console.h"
#include "framebuffer.h"
#include "font.h"
#include "marquee.h"
#include "mouse.h"
#include "fb_console_tb.h"
#include "colors.h"
#include "pit.h"
#include "types.h"

#define FONT_W 8
#define FONT_H 8
#define COLS (640 / FONT_W)
#define ROWS (480 / FONT_H)

static uint32_t cur_col = 0;
static uint32_t cur_row = 0;
static uint8_t color_fg = 0;
static uint8_t color_bg = 15;

/* Viewport: sub-region of the 80x60 text grid that con_* calls are confined
 * to. Defaults to the full screen (unchanged behaviour for old callers /
 * fullscreen programs). kernel_main.c narrows this per shell window. */
static uint32_t vp_col0 = 0;
static uint32_t vp_row0 = 0;
static uint32_t vp_cols = COLS;
static uint32_t vp_rows = ROWS;

/* Pencere metin bellegi: editor.sgs gibi metin tutulur, ekran ondan cizilir.
 * base: canli ekranin ilk satiri; top/left: su an bakilan yer. */
typedef struct {
    uint8_t *ch, *attr;
    uint16_t *len;
    uint32_t lines, cols;
    uint32_t first, base, line, col;
    uint32_t top, left;
    uint8_t page_attr;
    int sel;
    uint32_t sal, sac, sbl, sbc;
} textbuf_t;

static textbuf_t tbs[CON_TB_COUNT];
static textbuf_t *tb = 0;

/* hucre basina 1 bayt renk: kullanilan (fg,bg) ciftleri tablosu */
static uint8_t pair_fg[256], pair_bg[256];
static uint32_t pair_n = 0;

/* ------------------------------------------------------------------
 * Uygulama klavye imleci (sgs app'leri icin yanip sonen blok imlec)
 *
 * Konsol imlecinin (cur_col/cur_row) bulundugu 8x8 hucreyi, kabuktaki imlecle
 * ayni mantikla sari <-> siyah renkte yakip sondurur. Altindaki piksel
 * icerigi cur_save'de saklanir; konsole yazilirken once silinip (cur_erase)
 * islemden sonra yeni konumda tekrar cizilir (cur_draw).
 *
 * cur_busy > 0 iken (konsol/ekran islemi suruyor) con_cursor_pump() hicbir
 * sey cizmez; bu sayede gorev gecisleri imleci yari cizili birakamaz.
 * ------------------------------------------------------------------ */
#define CUR_BLINK_MS 500
#define CUR_COL_YELLOW 14
#define CUR_COL_BLACK 0

static volatile int cur_enabled = 0;
static volatile int cur_busy = 0;
static int cur_drawn = 0;
static int cur_phase = 0;
static uint32_t cur_px = 0, cur_py = 0;
static uint64_t cur_last_tick = 0;
static uint8_t cur_save[8][8];

static inline uint32_t cur_irq_save(void) {
    uint32_t flags;
    __asm__ volatile ("pushfl\n\tpopl %0\n\tcli" : "=r"(flags) :: "memory");
    return flags;
}

static inline void cur_irq_restore(uint32_t flags) {
    __asm__ volatile ("pushl %0\n\tpopfl" :: "r"(flags) : "memory", "cc");
}

static void cur_erase(void) {
    if (!cur_drawn) return;
    for (uint32_t y = 0; y < 8; y++)
        for (uint32_t x = 0; x < 8; x++)
            fb_put_pixel(cur_px + x, cur_py + y, cur_save[y][x]);
    cur_drawn = 0;
}

static void cur_draw(void) {
    if (!cur_enabled || cur_drawn || !fb_ready()) return;
    uint32_t c = cur_col, r = cur_row;
    if (tb) {                                  /* kaydirilmis gorunumde konumu */
        if (tb->col < tb->left || tb->line < tb->top) return;
        c = tb->col - tb->left; r = tb->line - tb->top;
        if (c >= vp_cols || r >= vp_rows) return;
    }
    cur_px = (vp_col0 + c) * FONT_W;
    cur_py = (vp_row0 + r) * FONT_H;
    uint8_t color = cur_phase ? CUR_COL_BLACK : CUR_COL_YELLOW;
    for (uint32_t y = 0; y < 8; y++) {
        for (uint32_t x = 0; x < 8; x++) {
            cur_save[y][x] = fb_get_pixel(cur_px + x, cur_py + y);
            fb_put_pixel(cur_px + x, cur_py + y, color);
        }
    }
    cur_drawn = 1;
}

/* Konsol islemlerini saran cift: begin imleci siler, end (en dis seviyede) cizer. */
static void cur_begin(void) {
    cur_busy++;
    cur_erase();
}

static void cur_end(void) {
    if (cur_busy == 1) cur_draw();
    cur_busy--;
}

void con_cursor_enable(int on) {
    cur_busy++;
    if (on) {
        if (!cur_enabled) {
            cur_enabled = 1;
            cur_phase = 0;
            cur_last_tick = pit_get_ticks();
        }
        if (cur_busy == 1) cur_draw();
    } else {
        cur_erase();
        cur_enabled = 0;
    }
    cur_busy--;
}

/* Ekran silinmeden once cagrilir: piksel geri yazmadan durumu sifirlar. */
void con_cursor_reset(void) {
    cur_enabled = 0;
    cur_drawn = 0;
    cur_busy = 0;
}

void con_cursor_pump(void) {
    if (!cur_enabled) return;

    uint32_t flags = cur_irq_save();
    if (!cur_busy) {
        uint64_t now = pit_get_ticks();
        if (!cur_drawn) {
            cur_last_tick = now;
            cur_draw();
        } else if (now - cur_last_tick >= CUR_BLINK_MS) {
            cur_last_tick = now;
            cur_phase = !cur_phase;
            cur_erase();
            cur_draw();
        }
    }
    cur_irq_restore(flags);
}

/* fb_putpixel/fb_fillrect/fb_text gibi dogrudan ekran cizimlerinde: dikdortgen
 * imlecin hucresine degiyorsa imleci siler (donus 1), con_cursor_fb_end tekrar cizer. */
int con_cursor_fb_begin(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    cur_busy++;
    if (cur_drawn && x < cur_px + 8 && x + w > cur_px &&
        y < cur_py + 8 && y + h > cur_py) {
        cur_erase();
        return 1;
    }
    cur_busy--;
    return 0;
}

void con_cursor_fb_end(int hit) {
    if (!hit) return;
    if (cur_busy == 1) cur_draw();
    cur_busy--;
}

/* ------------------------------------------------------------------
 * Sessiz mod (SysCmd arka plan komutlari): con_mute(1) ile konsola cizim
 * yapan islevler (yazi, silme, hucre cizimi) hicbir sey cizmez. Renk ve imlec
 * konumu degisiklikleri serbesttir; con_mute(0) mute oncesi durumu geri yukler.
 * ------------------------------------------------------------------ */
static volatile int con_muted = 0;
static uint8_t mute_fg, mute_bg;
static uint32_t mute_col, mute_row, mute_tline, mute_tcol;

void con_mute(int on) {
    if (on) {
        if (con_muted++ == 0) {
            mute_fg = color_fg; mute_bg = color_bg;
            mute_col = cur_col; mute_row = cur_row;
            if (tb) { mute_tline = tb->line; mute_tcol = tb->col; }
        }
    } else if (con_muted > 0 && --con_muted == 0) {
        color_fg = mute_fg; color_bg = mute_bg;
        cur_col = mute_col; cur_row = mute_row;
        if (tb) { tb->line = mute_tline; tb->col = mute_tcol; }
    }
}

static void render_char(uint32_t col, uint32_t row, char c, uint8_t fg, uint8_t bg) {
    const uint8_t *glyph = font_get(c);
    uint32_t px = (vp_col0 + col) * FONT_W;
    uint32_t py = (vp_row0 + row) * FONT_H;
    for (uint32_t y = 0; y < FONT_H; y++) {
        uint8_t bits = glyph[y];
        for (uint32_t x = 0; x < FONT_W; x++)
           fb_put_pixel(px + x, py + y, (bits & (1 << x)) ? fg : bg);
    }
}

static void scroll_up(void) {
    cur_row = vp_rows - 1;
    fb_fill_rect(vp_col0 * FONT_W, (vp_row0 + cur_row) * FONT_H,
                 vp_cols * FONT_W, FONT_H, color_bg);
}

/* ---- metin bellegi ---- */
static uint8_t pair_of(uint8_t fg, uint8_t bg) {
    for (uint32_t i = 0; i < pair_n; i++)
        if (pair_fg[i] == fg && pair_bg[i] == bg) return (uint8_t)i;
    if (pair_n >= 256) return 0;
    pair_fg[pair_n] = fg; pair_bg[pair_n] = bg;
    return (uint8_t)pair_n++;
}

static uint32_t tb_at(uint32_t line, uint32_t col) {
    return (line % tb->lines) * tb->cols + col;
}

static void tb_blank_line(uint32_t line) {
    for (uint32_t x = 0; x < tb->cols; x++) {
        tb->ch[tb_at(line, x)] = ' ';
        tb->attr[tb_at(line, x)] = tb->page_attr;
    }
    tb->len[line % tb->lines] = 0;
}

static int tb_visible(uint32_t line, uint32_t col) {
    return line >= tb->top && line - tb->top < vp_rows &&
           col >= tb->left && col - tb->left < vp_cols;
}

static int tb_selected(uint32_t line, uint32_t col) {
    if (!tb->sel || line < tb->sal || line > tb->sbl) return 0;
    if (line == tb->sal && col < tb->sac) return 0;
    if (line == tb->sbl) return col < tb->sbc;
    return col < tb->len[line % tb->lines];
}

static void tb_show_raw(uint32_t line, uint32_t col) {
    if (!tb_visible(line, col)) return;
    char c = ' ';
    uint8_t a = tb->page_attr;
    if (line >= tb->first && line < tb->base + vp_rows && col < tb->cols) {
        c = (char)tb->ch[tb_at(line, col)];
        a = tb->attr[tb_at(line, col)];
    }
    if (tb_selected(line, col))
        render_char(col - tb->left, line - tb->top, c, TKOS_COLOR_BLACK, TKOS_COLOR_AMBER);
    else
        render_char(col - tb->left, line - tb->top, c, pair_fg[a], pair_bg[a]);
}

static void tb_redraw(void) {
    uint32_t flags = cur_irq_save();
    mouse_hide_cursor();
    for (uint32_t r = 0; r < vp_rows; r++)
        for (uint32_t c = 0; c < vp_cols; c++)
            tb_show_raw(tb->top + r, tb->left + c);
    mouse_show_cursor();
    cur_irq_restore(flags);
}

static void tb_put_raw(uint32_t line, uint32_t col, char c, uint8_t fg, uint8_t bg) {
    if (col >= tb->cols || line < tb->first || line >= tb->base + vp_rows) return;
    tb->ch[tb_at(line, col)] = (uint8_t)c;
    tb->attr[tb_at(line, col)] = pair_of(fg, bg);
    if (c != ' ' && col + 1 > tb->len[line % tb->lines])
        tb->len[line % tb->lines] = (uint16_t)(col + 1);
    tb_show_raw(line, col);
}

/* Imlec canli ekranin altina indi: bir satir ac. Gecmise bakiliyorsa gorunum
 * yerinde kalir. */
static void tb_advance(void) {
    int live = (tb->top == tb->base);
    tb->base++;
    if (tb->base + vp_rows > tb->lines && tb->first < tb->base + vp_rows - tb->lines)
        tb->first = tb->base + vp_rows - tb->lines;
    tb_blank_line(tb->base + vp_rows - 1);
    if (tb->sel && tb->sal < tb->first) tb->sel = 0;

    if (live) {
        tb->top = tb->base;
        if (tb->left) { tb->left = 0; tb_redraw(); return; }
        uint32_t flags = cur_irq_save();
        mouse_hide_cursor();
        fb_scroll_rect(vp_col0 * FONT_W, vp_row0 * FONT_H, vp_cols * FONT_W,
                       vp_rows * FONT_H, FONT_H, pair_bg[tb->page_attr]);
        mouse_show_cursor();
        cur_irq_restore(flags);
    } else if (tb->top < tb->first) {
        tb->top = tb->first;
        tb_redraw();
    }
}

static void tb_newline(void) {
    tb->col = 0;
    tb->line++;
    if (tb->line >= tb->base + vp_rows) tb_advance();
    else if (tb->left && tb->top == tb->base) { tb->left = 0; tb_redraw(); }
}

static void tb_putchar(char c) {
    if (c == '\n') {
        uint32_t end = tb->col;
        for (uint32_t x = tb->col; x < tb->cols; x++)    /* renkli serit pencere genisliginde */
            tb_put_raw(tb->line, x, ' ', color_fg,
                       x < vp_cols ? color_bg : pair_bg[tb->page_attr]);
        if (end < tb->len[tb->line % tb->lines]) tb->len[tb->line % tb->lines] = (uint16_t)end;
        tb_newline();
    } else if (c == '\r') {
        tb->col = 0;
    } else if (c == '\b') {
        if (tb->col > 0) tb_put_raw(tb->line, --tb->col, ' ', color_fg, color_bg);
    } else {
        tb_put_raw(tb->line, tb->col, c, color_fg, color_bg);
        if (++tb->col >= tb->cols) tb_newline();
    }
}

static void tb_clear(void) {
    tb->page_attr = pair_of(color_fg, color_bg);
    tb->first = tb->base = tb->line = tb->col = tb->top = tb->left = 0;
    tb->sel = 0;
    for (uint32_t r = 0; r < vp_rows && r < tb->lines; r++) tb_blank_line(r);
}

void con_tb_attach(int id, void *mem, uint32_t lines, uint32_t cols) {
    if (id < 0 || id >= CON_TB_COUNT || !mem) return;
    textbuf_t *t = &tbs[id];
    t->ch = (uint8_t *)mem;
    t->attr = t->ch + lines * cols;
    t->len = (uint16_t *)(t->attr + lines * cols);
    t->lines = lines; t->cols = cols;
    t->first = t->base = t->line = t->col = t->top = t->left = 0;
    t->sel = 0;
}

void con_tb_select(int id) {
    cur_begin();
    tb = (id >= 0 && id < CON_TB_COUNT && tbs[id].ch) ? &tbs[id] : 0;
    cur_end();
}

uint32_t con_tb_width(void) { return tb ? tb->cols : vp_cols; }
uint32_t con_tb_first(void) { return tb ? tb->first : 0; }
uint32_t con_tb_line(void)  { return tb ? tb->line : cur_row; }

uint32_t con_tb_len(uint32_t line) {
    if (!tb || line < tb->first || line >= tb->base + vp_rows) return 0;
    return tb->len[line % tb->lines];
}

void con_tb_view(uint32_t *top, uint32_t *left) {
    *top = tb ? tb->top : 0;
    *left = tb ? tb->left : 0;
}

/* editor.sgs Follow(): imlec gorunumden cikarsa gorunumu kaydir */
void con_tb_follow(uint32_t line, uint32_t col) {
    if (!tb || con_muted) return;
    uint32_t top = tb->top, left = tb->left;
    if (line < top) top = line;
    if (line >= top + vp_rows) top = line - vp_rows + 1;
    if (col < vp_cols) left = 0;                      /* mumkunse satir basi gorunsun */
    else if (col < left) left = col;
    else if (col >= left + vp_cols) left = col - vp_cols + 1;
    if (top == tb->top && left == tb->left) return;
    cur_begin();
    tb->top = top; tb->left = left;
    tb_redraw();
    cur_end();
}

void con_tb_put(uint32_t line, uint32_t col, char c, uint8_t fg, uint8_t bg) {
    if (!tb || con_muted) return;
    cur_begin();
    tb_put_raw(line, col, c, fg, bg);
    cur_end();
}

void con_tb_show(uint32_t line, uint32_t col) {
    if (!tb || con_muted) return;
    cur_begin();
    tb_show_raw(line, col);
    cur_end();
}

void con_tb_show_as(uint32_t line, uint32_t col, uint8_t fg, uint8_t bg) {
    if (!tb || con_muted || !tb_visible(line, col) || col >= tb->cols) return;
    cur_begin();
    render_char(col - tb->left, line - tb->top, (char)tb->ch[tb_at(line, col)], fg, bg);
    cur_end();
}

void con_tb_sel_set(uint32_t al, uint32_t ac, uint32_t bl, uint32_t bc) {
    if (!tb || con_muted) return;
    cur_begin();
    tb->sal = al; tb->sac = ac; tb->sbl = bl; tb->sbc = bc;
    tb->sel = 1;
    tb_redraw();
    cur_end();
}

void con_tb_sel_clear(void) {
    if (!tb || !tb->sel || con_muted) return;
    cur_begin();
    tb->sel = 0;
    tb_redraw();
    cur_end();
}

int con_tb_sel_get(uint32_t *al, uint32_t *ac, uint32_t *bl, uint32_t *bc) {
    if (!tb || !tb->sel) return 0;
    *al = tb->sal; *ac = tb->sac; *bl = tb->sbl; *bc = tb->sbc;
    return 1;
}

int con_tb_sel_has(uint32_t line, uint32_t col) {
    return tb && tb_selected(line, col);
}

int con_tb_sel_visible(void) {
    if (!tb || !tb->sel) return 0;
    for (uint32_t line = tb->sal; line <= tb->sbl; line++) {
        if (line < tb->top || line - tb->top >= vp_rows) continue;
        uint32_t lo = (line == tb->sal) ? tb->sac : 0;
        uint32_t hi = (line == tb->sbl) ? tb->sbc : (uint32_t)tb->len[line % tb->lines] + 1;
        if (lo < hi && lo < tb->left + vp_cols && hi > tb->left) return 1;
    }
    return 0;
}

uint32_t con_tb_sel_copy(char *out, uint32_t cap) {
    uint32_t n = 0;
    if (!tb || !tb->sel) return 0;
    for (uint32_t line = tb->sal; line <= tb->sbl; line++) {
        uint32_t col = (line == tb->sal) ? tb->sac : 0;
        uint32_t end = (line == tb->sbl) ? tb->sbc : tb->len[line % tb->lines];
        for (; col < end && n < cap; col++) out[n++] = (char)tb->ch[tb_at(line, col)];
        if (line != tb->sbl && n < cap) out[n++] = '\n';
    }
    return n;
}

void con_tb_set_cursor(uint32_t line, uint32_t col) {
    if (!tb || line < tb->base || line >= tb->base + vp_rows || col >= tb->cols) return;
    cur_begin();
    tb->line = line; tb->col = col;
    cur_end();
}

void con_init(uint8_t fg, uint8_t bg) {
    color_fg = fg; color_bg = bg; cur_col = 0; cur_row = 0;
}

static void clear_raw(void) {
    fb_fill_rect(vp_col0 * FONT_W, vp_row0 * FONT_H,
                vp_cols * FONT_W, vp_rows * FONT_H, color_bg);
    cur_col = 0; cur_row = 0;
    if (tb) tb_clear();
}

void con_clear(void) { if (con_muted) return; cur_begin(); clear_raw(); cur_end(); }

void con_set_color(uint8_t fg, uint8_t bg) { color_fg = fg; color_bg = bg; }
void con_set_cursor(uint32_t col, uint32_t row) {
    if (tb) {                        /* ekran koordinati -> bellek satiri */
        cur_begin();
        if (col < tb->cols) tb->col = col;
        if (row < vp_rows) tb->line = tb->base + row;
        cur_end();
        return;
    }
    if (con_muted) {                 /* sessiz modda imleci cizme, sadece konumu tut */
        if (col < vp_cols) cur_col = col;
        if (row < vp_rows) cur_row = row;
        return;
    }
    cur_begin();
    if (col < vp_cols) cur_col = col;
    if (row < vp_rows) cur_row = row;
    cur_end();
}
void con_get_cursor(uint32_t *col, uint32_t *row) {
    if (col) *col = tb ? tb->col : cur_col;
    if (row) *row = tb ? tb->line - tb->base : cur_row;
}

static void putchar_raw(char c) {
    if (tb) { tb_putchar(c); return; }
    if (c == '\n') {
        for (uint32_t x = cur_col; x < vp_cols; x++)
            render_char(x, cur_row, ' ', color_fg, color_bg);
        cur_col = 0; cur_row++;
        if (cur_row >= vp_rows) scroll_up();
        return;
    }
    if (c == '\r') { cur_col = 0; return; }
    if (c == '\b') {
        if (cur_col > 0) { cur_col--; render_char(cur_col, cur_row, ' ', color_fg, color_bg); }
        return;
    }
    render_char(cur_col, cur_row, c, color_fg, color_bg);
    cur_col++;
    if (cur_col >= vp_cols) { cur_col = 0; cur_row++; if (cur_row >= vp_rows) scroll_up(); }
}

void con_putchar(char c) { if (con_muted) return; cur_begin(); putchar_raw(c); cur_end(); }

void con_print(const char *str) {
    if (!str || con_muted) return;
    cur_begin();
    while (*str) putchar_raw(*str++);
    cur_end();
}

void con_print_at(uint32_t col, uint32_t row, const char *str, uint8_t fg, uint8_t bg) {
    if (!str || con_muted || col >= vp_cols || row >= vp_rows) return;
    cur_begin();
    /* sabit konumlu yazi: sagda kesilir, alt satira tasmaz, kaydirmaz */
    for (; *str && *str != '\n' && col < vp_cols; col++, str++) {
        if (tb) tb_put_raw(tb->base + row, col, *str, fg, bg);
        else render_char(col, row, *str, fg, bg);
    }
    cur_end();
}

void con_print_hex(uint64_t val) {
    static const char hex[] = "0123456789ABCDEF";
    char buf[19];
    buf[0] = '0'; buf[1] = 'x';
    for (int i = 0; i < 16; i++)
        buf[2 + i] = hex[(val >> (60 - i * 4)) & 0xF];
    buf[18] = '\0';
    con_print(buf);
}

void con_print_dec(uint64_t val) {
    char buf[21]; int i = 20; buf[i] = '\0';
    if (val == 0) { con_putchar('0'); return; }
    while (val > 0 && i > 0) { buf[--i] = '0' + (val % 10); val /= 10; }
    con_print(&buf[i]);
}

/* Konsol alaninin sol ust hucresi (ekran hucre koordinati). Tam ekranda (0,0);
 * pencere modunda pencerenin icerik alani. Piksel = hucre * 8. */
void con_vp_origin(uint32_t *col0, uint32_t *row0) {
    if (col0) *col0 = vp_col0;
    if (row0) *row0 = vp_row0;
}

uint32_t con_cols(void) { return vp_cols; }
uint32_t con_rows(void) { return vp_rows; }

void con_render_cell(uint32_t col, uint32_t row, char c, uint8_t fg, uint8_t bg) {
    if (con_muted || col >= vp_cols || row >= vp_rows) return;
    cur_begin();
    if (tb) tb_put_raw(tb->base + row, col, c, fg, bg);
    else render_char(col, row, c, fg, bg);
    cur_end();
}

void con_set_viewport(uint32_t col0, uint32_t row0, uint32_t cols, uint32_t rows) {
    if (col0 >= COLS || row0 >= ROWS) return;
    cur_begin();
    if (col0 + cols > COLS) cols = COLS - col0;
    if (row0 + rows > ROWS) rows = ROWS - row0;
    vp_col0 = col0; vp_row0 = row0; vp_cols = cols; vp_rows = rows;
    if (cur_col >= vp_cols) cur_col = 0;
    if (cur_row >= vp_rows) cur_row = 0;
    cur_end();
}

void con_reset_viewport(void) {
    cur_begin();
    vp_col0 = 0; vp_row0 = 0; vp_cols = COLS; vp_rows = ROWS;
    tb = 0;
    cur_end();
}

/* ------------------------------------------------------------------
 * Ekran metni dokumu (sgs ScrPrnt icin)
 *
 * Konsol yazilari dogrudan piksele cizildigi icin metin tamponu yoktur;
 * her 8x8 hucre piksellerinden geri okunur. Hucrede iki renk
 * varsa hangisinin zemin oldugu onceden bilinmez: once (7,0) pikselinin
 * rengi zemin sayilir, glif bulunamazsa tersi denenir.
 * Taniyamazsa (grafik, kayan yazi parcasi vb.) bosluk sayilir.
 * ------------------------------------------------------------------ */
static char match_glyph(const uint8_t *rows) {
    for (int c = 0x21; c <= 0x7E; c++) {
        const uint8_t *g = font_get((char)c);
        int same = 1;
        for (int y = 0; y < 8; y++) if (g[y] != rows[y]) { same = 0; break; }
        if (same) return (char)c;
    }
    for (int i = 0; i < FONT_TR_COUNT; i++) {
        const uint8_t *g = font8x8_tr[i];
        int same = 1;
        for (int y = 0; y < 8; y++) if (g[y] != rows[y]) { same = 0; break; }
        if (same) return (char)font8x8_tr_code[i];
    }
    return ' ';
}

static char read_cell(uint32_t gx, uint32_t gy) {
    uint32_t px = gx * FONT_W, py = gy * FONT_H;
    if (marquee_overlaps((int32_t)px, (int32_t)py, FONT_W, FONT_H)) return ' ';

    /* (7,0) cogu glifte zemindir, ama her glifte degil: iki ihtimali de dene */
    uint8_t first = fb_get_pixel(px + 7, py);
    uint8_t other = 0;
    int have_other = 0;
    uint8_t rows[8];

    for (uint32_t y = 0; y < 8; y++) {
        uint8_t bits = 0;
        for (uint32_t x = 0; x < 8; x++) {
            uint8_t p = fb_get_pixel(px + x, py + y);
            if (p == first) continue;
            if (!have_other) { other = p; have_other = 1; }
            else if (p != other) return ' ';
            bits |= (uint8_t)(1u << x);
        }
        rows[y] = bits;
    }
    if (!have_other) return ' ';

    char c = match_glyph(rows);          /* (7,0) zemin */
    if (c != ' ') return c;
    for (int y = 0; y < 8; y++) rows[y] = (uint8_t)~rows[y];
    return match_glyph(rows);            /* (7,0) harfin parcasi */
}

/* Gorunur konsol alanindaki (viewport) metni out'a yazar: satir sonlari '\n',
 * satir sonu bosluklari ve sondaki bos satirlar atilir. first_row'dan onceki
 * satirlar (sgs banner satiri) alinmaz. Yazilan bayt sayisini dondurur. */
uint32_t con_dump_text(char *out, uint32_t cap, uint32_t first_row) {
    uint32_t n = 0, keep = 0;
    char line[COLS];

    if (!out || cap == 0) return 0;

    cur_begin();
    for (uint32_t row = first_row; row < vp_rows; row++) {
        uint32_t used = 0;
        for (uint32_t col = 0; col < vp_cols; col++) {
            char c = read_cell(vp_col0 + col, vp_row0 + row);
            line[col] = c;
            if (c != ' ') used = col + 1;
        }
        if (n + used + 1 > cap) break;
        for (uint32_t i = 0; i < used; i++) out[n++] = line[i];
        out[n++] = '\n';
        if (used) keep = n;
    }
    cur_end();
    return keep;
}
