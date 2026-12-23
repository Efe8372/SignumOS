/*
 * test003.c
 * SignumScript cevirici (sgsc.py) tarafindan test003.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define SGS_BANNER_H 8
#define SGS_BANNER_COL 17
#define SGS_BANNER_FG 0

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
/* melodi: { Hz, ms } ciftleri; Hz == 0 sessizlik (rest). Notalar arasi 20 ms bosluk. */
static void sgs_sounds(const uint32_t (*m)[2], unsigned long n) {
    unsigned long i;
    for (i = 0; i < n; i++) {
        if (m[i][0]) sys_snd_freq(m[i][0]); else sys_snd_stop();
        sys_sleep_ms(m[i][1]);
        sys_snd_stop();
        sys_sleep_ms(20);
    }
}

/* ---- butonlar: kayit (arkaplandaki isim) + dolu dikdortgen + ortalanmis yazi ---- */
typedef struct { long x, y, w, h; int on; } sgs_btn_t;
static sgs_btn_t sgs_btns[3];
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
    sys_snd_stop();
    sys_kbcursor(0);
    if (sgs_mid >= 0) sys_marquee_destroy(sgs_mid);
    sys_kbd_unfocus();
    sys_hud_show();
    sys_exit(0);
}

/* ---------------- degiskenler (hepsi global) ---------------- */
static const uint32_t sgs_snd_mel_test_[][2] = { { 587, 1000 }, { 880, 1000 } };
static uint16_t mx;
static uint16_t my;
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

    /* 3: Button(100, 45, 40, 40, MINT, "MEL", Button_MEL); */
    sgs_button(0, 100, 45, 40, 40, 19 /* MINT */, "MEL");
    /* 4: Button(180, 45, 40, 40, OLIVE, "EXIT", Button_EXIT); */
    sgs_button(1, 180, 45, 40, 40, 20 /* OLIVE */, "EXIT");
    /* 5: Button(260, 45, 40, 40, COPPER, "CALC", Button_CALC); */
    sgs_button(2, 260, 45, 40, 40, 21 /* COPPER */, "CALC");
    /* 20: until (KEY == "\27") { */
    while (!(KEY == '\033')) {
        /* 21: PUTS mx, mouse_x(); */
        mx = sgs_mouse_x();
        /* 22: PUTS my, mouse_y(); */
        my = sgs_mouse_y();
        /* 23: PUTS ml, mouse_left(); */
        ml = sgs_mouse_btn(TKOS_MOUSE_BTN_LEFT);
        /* 24: if (ml == 1) { */
        if (ml == 1) {
            /* 25: if (mx < 140) { */
            if (mx < 140) {
                /* 26: if (mx > 100) { */
                if (mx > 100) {
                    /* 27: if (my < 85) { */
                    if (my < 85) {
                        /* 28: if (my > 45) { */
                        if (my > 45) {
                            /* 29: Sounds(mel_test); */
                            sgs_sounds(sgs_snd_mel_test_, sizeof(sgs_snd_mel_test_) / sizeof(sgs_snd_mel_test_[0]));
                        }
                    }
                }
            } else if (mx < 220) {
                /* 35: if (mx > 180) { */
                if (mx > 180) {
                    /* 36: if (my < 85) { */
                    if (my < 85) {
                        /* 37: if (my > 45) { */
                        if (my > 45) {
                            /* 38: goto st 00; */
                            sgs_quit();
                        }
                    }
                }
            } else if (mx < 300) {
                /* 44: if (mx > 260) { */
                if (mx > 260) {
                    /* 45: if (my < 85) { */
                    if (my < 85) {
                        /* 46: if (my > 45) { */
                        if (my > 45) {
                            /* 47: SysCmd("exec2 CALC.TKX"); */
                            (void)sys_syscmd("exec2 CALC.TKX");
                        }
                    }
                }
            }
        }
        /* 54: PUTS KEY, key_get(); */
        KEY = sgs_key_get();
        sys_yield();
    }

    sgs_quit();
}
