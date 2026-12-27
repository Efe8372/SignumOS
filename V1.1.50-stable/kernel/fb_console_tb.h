#pragma once
/* Pencere metin bellegi (scrollback). fb_console.c icinde.
 * Satir numaralari mutlaktir (0'dan artar); bellek halka seklinde kullanilir. */
#include "types.h"

#define CON_TB_COUNT 2
#define CON_TB_BYTES(lines, cols) ((uint32_t)(lines) * (2u * (uint32_t)(cols) + 2u))

void     con_tb_attach(int id, void *mem, uint32_t lines, uint32_t cols);
void     con_tb_select(int id);                  /* -1 = bellek yok (tam ekran) */
uint32_t con_tb_width(void);
uint32_t con_tb_first(void);                     /* bellekteki en eski satir */
uint32_t con_tb_line(void);                      /* konsol imlecinin satiri */
uint32_t con_tb_len(uint32_t line);
void     con_tb_view(uint32_t *top, uint32_t *left);
void     con_tb_follow(uint32_t line, uint32_t col);   /* hucreyi gorunur yap */
void     con_tb_put(uint32_t line, uint32_t col, char c, uint8_t fg, uint8_t bg);
void     con_tb_show(uint32_t line, uint32_t col);     /* kayitli renklerle ciz */
void     con_tb_show_as(uint32_t line, uint32_t col, uint8_t fg, uint8_t bg);
void     con_tb_set_cursor(uint32_t line, uint32_t col);

/* Selection [a, b) in reading order; kept per buffer. */
void     con_tb_sel_set(uint32_t al, uint32_t ac, uint32_t bl, uint32_t bc);
void     con_tb_sel_clear(void);
int      con_tb_sel_get(uint32_t *al, uint32_t *ac, uint32_t *bl, uint32_t *bc);
int      con_tb_sel_has(uint32_t line, uint32_t col);
int      con_tb_sel_visible(void);
uint32_t con_tb_sel_copy(char *out, uint32_t cap);
