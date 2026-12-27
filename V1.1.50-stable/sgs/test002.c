/*
 * test002.c
 * SignumScript cevirici (sgsc.py) tarafindan test002.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define SGS_BANNER_H 8
#define SGS_BANNER_COL 17
#define SGS_BANNER_FG 0

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
/* ---- butonlar: kayit (arkaplandaki isim) + dolu dikdortgen + ortalanmis yazi ---- */
typedef struct { long x, y, w, h; int on; } sgs_btn_t;
static sgs_btn_t sgs_btns[1];
/* zemin rengine gore okunakli yazi rengi (0 siyah / 15 beyaz) */
static const unsigned char sgs_btn_fg[25] = { 15, 15, 0, 0, 15, 15, 15, 0, 15, 15, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static void sgs_button(int id, long x, long y, long w, long h, unsigned long color, const char *text) {
    unsigned long n = 0, tw, fg = 0;
    if (w < 1 || h < 1 || x < 0 || y < 0) return;
    sgs_btns[id].x = x; sgs_btns[id].y = y;
    sgs_btns[id].w = w; sgs_btns[id].h = h;
    sgs_btns[id].on = 1;
    sys_fb_fillrect(x, y, w, h, color);
    while (text[n] && text[n] != '\n') n++;
    tw = n * 8;
    if (tw > (unsigned long)w) { n = (unsigned long)w / 8; tw = n * 8; }
    if (n == 0 || h < 8) return;
    if (color < 25) fg = sgs_btn_fg[color];
    sys_fb_text(x + ((unsigned long)w - tw) / 2, y + ((unsigned long)h - 8) / 2,
                text, fg, color, tw);
}
static void sgs_button_del(int id, unsigned long color) {
    if (!sgs_btns[id].on) return;
    sys_fb_fillrect(sgs_btns[id].x, sgs_btns[id].y, sgs_btns[id].w, sgs_btns[id].h, color);
    sgs_btns[id].on = 0;
}

static unsigned long sgs_screen_w(void) { tkos_fb_info_t i; sys_fb_info(&i); return i.w; }
static unsigned long sgs_screen_h(void) { tkos_fb_info_t i; sys_fb_info(&i); return i.h; }
static void sgs_fill(unsigned long color) {
    tkos_fb_info_t i;
    sys_fb_info(&i);
    sys_fb_fillrect(0, 0, i.w, i.h, color);
}

/* tus varsa oku, yoksa 0 don (beklemez) */
static char sgs_key_get(void) {
    return sys_kbhit() ? sys_getc() : 0;
}

static long sgs_mouse_x(void) { tkos_mouse_state_t m; sys_mouse_state(&m); return m.x; }
static long sgs_mouse_y(void) { tkos_mouse_state_t m; sys_mouse_state(&m); return m.y; }
static long sgs_mouse_btn(unsigned long mask) {
    tkos_mouse_state_t m;
    sys_mouse_state(&m);
    return (m.buttons & mask) ? 1 : 0;
}

static int sgs_mid = -1;   /* marquee numarasi */

/* programi bitir: temizlik + sys_exit */
static void sgs_quit(void) {
    sys_kbcursor(0);
    if (sgs_mid >= 0) sys_marquee_destroy(sgs_mid);
    sys_kbd_unfocus();
    sys_hud_show();
    sys_exit(0);
}

/* ---------------- degiskenler (hepsi global) ---------------- */
static uint8_t mx;
static uint8_t my;
static uint8_t ml;
static uint8_t KEY;

/* ---------------- program ---------------- */
void tkx_main(void) {
    tkos_fb_info_t sgs_info;

    sys_hud_hide();
    sys_fb_info(&sgs_info);
    sys_fb_fillrect(0, 0, sgs_info.w, sgs_info.h, 15);
    sys_fb_fillrect(0, 0, sgs_info.w, SGS_BANNER_H, SGS_BANNER_COL);
    sgs_mid = sys_marquee_create(0, 0, (int)sgs_info.w, SGS_BANNER_H,
                                 "PROGRAM - TEST-001", SGS_BANNER_FG, SGS_BANNER_COL, 8);
    sys_con_setcursor(0, 1);
    sys_con_setcolor(0, 15);
    sys_kbcursor(1);          /* varsayilan: klavye imleci acik (KbOff() ile kapanir) */

    /* 3: Button(100, 45, 40, 40, MINT, "TEST", Button_TEST); */
    sgs_button(0, 100, 45, 40, 40, 19 /* MINT */, "TEST");
    /* 10: PUTS mx, mouse_x(); */
    mx = sgs_mouse_x();
    /* 11: PUTS my, mouse_y(); */
    my = sgs_mouse_y();
    /* 12: PUTS ml, mouse_left(); */
    ml = sgs_mouse_btn(TKOS_MOUSE_BTN_LEFT);
    /* 14: until (KEY == "\27") { */
    while (!(KEY == '\033')) {
        /* 15: if (ml == 1) { */
        if (ml == 1) {
            /* 16: if (mx < 140) { */
            if (mx < 140) {
                /* 17: if (mx > 100) { */
                if (mx > 100) {
                    /* 18: if (my < 85) { */
                    if (my < 85) {
                        /* 19: if (my > 45) { */
                        if (my > 45) {
                            /* 20: fill(RED); */
                            sgs_fill(12 /* RED */);
                        }
                    }
                }
            }
        }
        /* 26: PUTS KEY, key_get(); */
        KEY = sgs_key_get();
        sys_yield();
    }

    sgs_quit();
}
