/*
 * hello.c
 * SignumScript cevirici (sgsc.py) tarafindan hello.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define SGS_BANNER_H 8

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
static unsigned long sgs_screen_w(void) { tkos_fb_info_t i; sys_fb_info(&i); return i.w; }
static unsigned long sgs_screen_h(void) { tkos_fb_info_t i; sys_fb_info(&i); return i.h; }
static void sgs_fill(unsigned long color) {
    tkos_fb_info_t i;
    sys_fb_info(&i);
    sys_fb_fillrect(0, 0, i.w, i.h, color);
}

static int sgs_mid = -1;   /* marquee numarasi */

/* programi bitir: temizlik + sys_exit */
static void sgs_quit(void) {
    if (sgs_mid >= 0) sys_marquee_destroy(sgs_mid);
    sys_kbd_unfocus();
    sys_hud_show();
    sys_exit(0);
}

/* ---------------- program ---------------- */
void tkx_main(void) {
    tkos_fb_info_t sgs_info;

    sys_hud_hide();
    sys_fb_info(&sgs_info);
    sys_fb_fillrect(0, 0, sgs_info.w, sgs_info.h, 15);
    sys_fb_fillrect(0, 0, sgs_info.w, SGS_BANNER_H, 10);
    sgs_mid = sys_marquee_create(0, 0, (int)sgs_info.w, SGS_BANNER_H,
                                 "PROGRAM - HELLO - TEST SGS", 15, 10, 8);
    sys_con_setcursor(0, 1);
    sys_con_setcolor(0, 15);

    /* 3: fill(RED); */
    sgs_fill(12 /* RED */);
    /* 5: key_wait(); */
    (void)sys_getc();

    sgs_quit();
}
