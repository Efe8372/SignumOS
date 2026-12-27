#pragma once
#include "types.h"

void con_init(uint8_t fg, uint8_t bg);
void con_clear(void);
void con_putchar(char c);
void con_print(const char *str);
void con_print_at(uint32_t col, uint32_t row,
                  const char *str,
                  uint8_t fg, uint8_t bg);
void con_set_color(uint8_t fg, uint8_t bg);
void con_set_cursor(uint32_t col, uint32_t row);
void con_get_cursor(uint32_t *col, uint32_t *row);


void con_print_hex(uint64_t val);
void con_print_dec(uint64_t val);

uint32_t con_cols(void);
uint32_t con_rows(void);
void con_render_cell(uint32_t col, uint32_t row, char c, uint8_t fg, uint8_t bg);

void con_set_viewport(uint32_t col0, uint32_t row0, uint32_t cols, uint32_t rows);
void con_reset_viewport(void);

/* Uygulama klavye imleci: konsol imlecinde yanip sonen blok (sgs app'leri).
 * pump ana donguden cagrilir; reset ekran silinmeden once (desktop_init). */
void con_cursor_enable(int on);
void con_cursor_reset(void);
void con_cursor_pump(void);

/* Dogrudan ekran cizimlerini imlecle uyumlu yapar (tkx_api.c sarmalayicilari). */
int con_cursor_fb_begin(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
void con_cursor_fb_end(int hit);

/* Gorunur konsol alanindaki yaziyi (piksellerden geri okuyarak) out'a yazar. */
uint32_t con_dump_text(char *out, uint32_t cap, uint32_t first_row);

/* Sessiz mod: acikken konsola yazi/silme/hucre cizimi yapilmaz; kapaninca
 * renk ve imlec konumu eski haline doner (ic ice cagrilabilir). */
void con_mute(int on);

/* Konsol alaninin sol ust hucresi (tam ekranda 0,0). */
void con_vp_origin(uint32_t *col0, uint32_t *row0);
