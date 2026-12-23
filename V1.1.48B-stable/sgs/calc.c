/*
 * calc.c
 * SignumScript cevirici (sgsc.py) tarafindan calc.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define SGS_BANNER_H 8

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
static unsigned long sgs_slen(const char *s) {
    unsigned long n = 0;
    while (s[n]) n++;
    return n;
}

static int sgs_scmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/* 32-bit derlemede libgcc yok: 64-bit bolmeyi kendimiz yapiyoruz */
static uint64_t sgs_udivmod64(uint64_t n, uint64_t d, uint64_t *rem) {
    uint64_t q = 0, r = 0;
    int i;
    if (d == 0) { if (rem) *rem = 0; return 0; }
    if ((uint32_t)(n >> 32) == 0 && (uint32_t)(d >> 32) == 0) {
        uint32_t n32 = (uint32_t)n, d32 = (uint32_t)d;
        if (rem) *rem = n32 % d32;
        return n32 / d32;
    }
    for (i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1);
        if (r >= d) { r -= d; q |= (uint64_t)1 << i; }
    }
    if (rem) *rem = r;
    return q;
}
static uint64_t sgs_divu64(uint64_t a, uint64_t b) {
    return sgs_udivmod64(a, b, 0);
}
static int64_t sgs_divi64(int64_t a, int64_t b) {
    int neg = 0;
    uint64_t ua, ub, q;
    if (a < 0) { neg = !neg; ua = (uint64_t)0 - (uint64_t)a; } else ua = (uint64_t)a;
    if (b < 0) { neg = !neg; ub = (uint64_t)0 - (uint64_t)b; } else ub = (uint64_t)b;
    q = sgs_udivmod64(ua, ub, 0);
    return neg ? (int64_t)((uint64_t)0 - q) : (int64_t)q;
}

/* sayiyi yaziya cevir; buf en az 24 bayt; donen isaretci buf icinde */
static char *sgs_u2s(uint64_t v, char *buf) {
    int i = 23;
    buf[i] = 0;
    if (v == 0) { buf[--i] = '0'; return buf + i; }
    if ((uint32_t)(v >> 32) == 0) {
        uint32_t w = (uint32_t)v;
        while (w > 0) { buf[--i] = (char)('0' + w % 10); w /= 10; }
    } else {
        while (v > 0) {
            uint64_t r;
            v = sgs_udivmod64(v, 10, &r);
            buf[--i] = (char)('0' + (uint32_t)r);
        }
    }
    return buf + i;
}
static char *sgs_i2s(int64_t v, char *buf) {
    if (v < 0) {
        char *p = sgs_u2s((uint64_t)0 - (uint64_t)v, buf);
        *--p = '-';
        return p;
    }
    return sgs_u2s((uint64_t)v, buf);
}

static void sgs_put_u(uint64_t v) { char b[24]; sys_write(sgs_u2s(v, b)); }
static void sgs_put_i(int64_t v) { char b[24]; sys_write(sgs_i2s(v, b)); }

/* val: bastaki sayiyi oku (harfte durur)   num: tum rakamlari topla */
static uint64_t sgs_val(const char *s) {
    uint64_t v = 0;
    int neg = 0;
    while (*s == ' ') s++;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (uint64_t)(*s - '0'); s++; }
    return neg ? (uint64_t)0 - v : v;
}
static uint64_t sgs_num(const char *s) {
    uint64_t v = 0;
    for (; *s; s++)
        if (*s >= '0' && *s <= '9') v = v * 10 + (uint64_t)(*s - '0');
    return v;
}

/* klavyeden satir oku: Enter'a kadar, yansitarak; '\n' metne DAHIL (ELVES gibi) */
static void sgs_readv(char *dst, unsigned long cap, const char *prompt) {
    unsigned long n = 0;
    if (prompt) sys_write(prompt);
    for (;;) {
        char c = sys_getc();
        if (c == '\n' || c == '\r') {
            sys_putc('\n');
            if (n < cap) dst[n++] = '\n';
            break;
        }
        if (c == '\b') {
            if (n > 0) { n--; sys_putc('\b'); }
            continue;
        }
        if (c >= 0x20 && c < 0x7F && n + 1 < cap) {
            dst[n++] = c;
            sys_putc(c);
        }
    }
    while (n <= cap) dst[n++] = 0;
}

static uint64_t sgs_readv_num(const char *prompt) {
    char tmp[34];
    sgs_readv(tmp, 32, prompt);
    return sgs_val(tmp);
}

static int sgs_mid = -1;   /* marquee numarasi */

/* programi bitir: temizlik + sys_exit */
static void sgs_quit(void) {
    if (sgs_mid >= 0) sys_marquee_destroy(sgs_mid);
    sys_kbd_unfocus();
    sys_hud_show();
    sys_exit(0);
}

/* ---------------- degiskenler (hepsi global) ---------------- */
static int16_t CALC_N1;
static int16_t CALC_N2;
static char CALC_OP[3];
static int32_t CALC_OUT;
static uint8_t CALC_KEY;

/* ---------------- program ---------------- */
void tkx_main(void) {
    tkos_fb_info_t sgs_info;

    sys_hud_hide();
    sys_fb_info(&sgs_info);
    sys_fb_fillrect(0, 0, sgs_info.w, sgs_info.h, 15);
    sys_fb_fillrect(0, 0, sgs_info.w, SGS_BANNER_H, 10);
    sgs_mid = sys_marquee_create(0, 0, (int)sgs_info.w, SGS_BANNER_H,
                                 "PROGRAM - CALC", 15, 10, 8);
    sys_con_setcursor(0, 1);
    sys_con_setcolor(0, 15);

    /* 9: PUTS CALC_KEY, 0; */
    CALC_KEY = 0;
    /* 10: PUTS CALC_N1, readv("First Num: "); */
    CALC_N1 = sgs_readv_num("First Num: ");
    /* 11: PUTS CALC_N2, readv("Second Num: "); */
    CALC_N2 = sgs_readv_num("Second Num: ");
    /* 12: PUTS CALC_OP, readv("Operator(+-* /): "); */
    sgs_readv(CALC_OP, 2, "Operator(+-*/): ");
    /* 13: PUTS CALC_OP[vlen(CALC_OP)], "\00"; */
    CALC_OP[(sgs_slen(CALC_OP)) - 1] = '\000';
    /* 15: if (vcmp(CALC_OP, "+") == 0) { */
    if (sgs_scmp(CALC_OP, "+") == 0) {
        /* 16: PUTS CALC_OUT, (CALC_N1 + CALC_N2); */
        CALC_OUT = CALC_N1 + CALC_N2;
        /* 17: msgv(#i, CALC_OUT); */
        sgs_put_i(CALC_OUT);
        /* 18: msgv("\n"); */
        sys_write("\n");
        /* 19: msgv("ESC for exit\n"); */
        sys_write("ESC for exit\n");
        /* 20: until (CALC_KEY == "\27") { */
        while (!(CALC_KEY == '\033')) {
            /* 21: PUTS CALC_KEY, key_wait(); */
            CALC_KEY = sys_getc();
            sys_yield();
        }
    } else if (sgs_scmp(CALC_OP, "-") == 0) {
        /* 25: PUTS CALC_OUT, (CALC_N1 - CALC_N2); */
        CALC_OUT = CALC_N1 - CALC_N2;
        /* 26: msgv(#i, CALC_OUT); */
        sgs_put_i(CALC_OUT);
        /* 27: msgv("\n"); */
        sys_write("\n");
        /* 28: msgv("ESC for exit\n"); */
        sys_write("ESC for exit\n");
        /* 29: until (CALC_KEY == "\27") { */
        while (!(CALC_KEY == '\033')) {
            /* 30: PUTS CALC_KEY, key_wait(); */
            CALC_KEY = sys_getc();
            sys_yield();
        }
    } else if (sgs_scmp(CALC_OP, "*") == 0) {
        /* 34: PUTS CALC_OUT, (CALC_N1 * CALC_N2); */
        CALC_OUT = CALC_N1 * CALC_N2;
        /* 35: msgv(#i, CALC_OUT); */
        sgs_put_i(CALC_OUT);
        /* 36: msgv("\n"); */
        sys_write("\n");
        /* 37: msgv("ESC for exit\n"); */
        sys_write("ESC for exit\n");
        /* 38: until (CALC_KEY == "\27") { */
        while (!(CALC_KEY == '\033')) {
            /* 39: PUTS CALC_KEY, key_wait(); */
            CALC_KEY = sys_getc();
            sys_yield();
        }
    } else if (sgs_scmp(CALC_OP, "/") == 0) {
        /* 43: PUTS CALC_OUT, (CALC_N1 * CALC_N2); */
        CALC_OUT = CALC_N1 * CALC_N2;
        /* 44: msgv(#i, CALC_OUT); */
        sgs_put_i(CALC_OUT);
        /* 45: msgv("\n"); */
        sys_write("\n");
        /* 46: msgv("ESC for exit\n"); */
        sys_write("ESC for exit\n");
        /* 47: until (CALC_KEY == "\27") { */
        while (!(CALC_KEY == '\033')) {
            /* 48: PUTS CALC_KEY, key_wait(); */
            CALC_KEY = sys_getc();
            sys_yield();
        }
    }

    sgs_quit();
}
