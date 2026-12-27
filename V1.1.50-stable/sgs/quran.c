/*
 * quran.c
 * SignumScript cevirici (sgsc.py) tarafindan quran.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define SGS_NUMONE 1
static unsigned long sgs_clr_epoch;      /* clear() sayaci (PrntScr_NumOne bos satir kurali) */
#define sgs_kbhit() sys_kbhit()
#define sgs_getc() sys_getc()
#define SGS_YIELD() sys_yield()

#define SGS_BANNER_H 8
#define SGS_BANNER_COL 24
#define SGS_BANNER_FG 0

/* LEFT/RIGHT penceresi (app 3. parametresi); pencere yoksa sgs_win_ok = 0 */
static tkos_win_t sgs_win;
static int sgs_win_ok = 0;

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
/* metni mantiksal kapasiteye (cap) kadar kopyala, kalan kismi sifirla */
static void sgs_scopy(char *dst, unsigned long cap, const char *src) {
    unsigned long i = 0;
    while (i < cap && src[i]) { dst[i] = src[i]; i++; }
    while (i <= cap) { dst[i] = 0; i++; }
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

static unsigned long sgs_bg = 15;   /* o anki zemin rengi */
static unsigned long sgs_fg = 0;    /* o anki yazi rengi */
static void sgs_color(unsigned long fg, unsigned long bg) {
    sgs_bg = bg;
    sgs_fg = fg;
    sys_con_setcolor(fg, bg);
}

static void sgs_clear(void) {
#ifdef SGS_NUMONE
    sgs_clr_epoch++;        /* PrntScr_NumOne: temizlikten sonraki ilk madde bos satirsiz baslar */
#endif
#ifdef SGS_VIEW
    sgs_pv_off();           /* kaydirmali goruntuleyici varsa kapanir */
#endif
    if (sgs_win_ok) {       /* yalnizca kendi penceresini temizler */
        sys_fb_fillrect(sgs_win.col0 * 8, sgs_win.row0 * 8, sgs_win.cols * 8, sgs_win.rows * 8, sgs_bg);
        sys_con_setcursor(sgs_win.col0, sgs_win.row0);
    } else {
        tkos_fb_info_t i;
        sys_fb_info(&i);
        sys_fb_fillrect(0, SGS_BANNER_H, i.w, i.h - SGS_BANNER_H, sgs_bg);
        sys_con_setcursor(0, 1);
    }
}

/* bekleme: TXT_Auto / kaydirmali PrntScr varsa beklerken de onlari isler */
static void sgs_wait_ms(unsigned long ms) {
#ifdef SGS_POLL
    unsigned long end = sys_uptime_ms() + ms;
    while ((long)(sys_uptime_ms() - end) < 0) { SGS_YIELD(); }
#else
    sys_sleep_ms(ms);
#endif
}

/* n verilirse 1..n, n==0 ise ham 32-bit rastgele sayi */
static unsigned long sgs_rand(unsigned long n) {
    unsigned long r = sys_rand();
    return n ? 1 + r % n : r;
}

static void sgs_type_str_u(char *dst, unsigned long cap, uint64_t v) {
    char b[24];
    sgs_scopy(dst, cap, sgs_u2s(v, b));
}
static void sgs_type_str_i(char *dst, unsigned long cap, int64_t v) {
    char b[24];
    sgs_scopy(dst, cap, sgs_i2s(v, b));
}

static char sgs_tmp[1025];
/* right: a+b   left: b+a  (dst, a ya da b ile ayni dizi olabilir) */
static void sgs_add_str(char *dst, unsigned long cap, const char *a, const char *b, int right) {
    unsigned long n = 0;
    const char *first = right ? a : b;
    const char *second = right ? b : a;
    while (*first && n < 1024) sgs_tmp[n++] = *first++;
    while (*second && n < 1024) sgs_tmp[n++] = *second++;
    sgs_tmp[n] = 0;
    sgs_scopy(dst, cap, sgs_tmp);
}

/* ---- dosya katmani: open dosyayi belleğe alir, close diske yazar ---- */
#define SGS_FILE_CAP 16384
#define SGS_FM_A 0
#define SGS_FM_W 1
#define SGS_FM_R 2
typedef struct {
    char *buf;
    unsigned long len, pos;
    int mode, ok;
    unsigned long drive;
    char name[16];
    unsigned long no_idx, no_epoch;     /* PrntScr_NumOne: siradaki madde, son basim donemi */
    unsigned long no_pick;              /* PrntScr_NumOne(@f, n): istenen madde no (0 = siradaki) */
    int no_any;
} sgs_file_t;

static void sgs_fclose(sgs_file_t *f) {
    if (!f->buf) return;
    if (f->mode != SGS_FM_R && f->ok) sys_fwrite(f->drive, f->name, f->buf, f->len);
    sys_free(f->buf);
    f->buf = 0;
    f->len = f->pos = 0;
    f->ok = 0;
}
static void sgs_fopen(sgs_file_t *f, const char *name, int mode, unsigned long drive) {
    unsigned long i;
    long n;
    if (f->buf) sgs_fclose(f);
    f->len = f->pos = 0;
    f->mode = mode;
    f->drive = drive;
    f->ok = 0;
    f->no_idx = 0;
    f->no_pick = 0;
    f->no_any = 0;
    for (i = 0; i < 15 && name[i] && name[i] != '\n'; i++) f->name[i] = name[i];
    f->name[i] = 0;
    f->buf = (char *)sys_alloc(SGS_FILE_CAP + 1);
    if (!f->buf) return;
    if (mode == SGS_FM_A) { f->ok = 1; return; }     /* a: bos baslar, close'ta bastan yazilir */
    n = sys_fread(drive, f->name, f->buf, SGS_FILE_CAP);
    if (n >= 0) { f->len = (unsigned long)n; f->ok = 1; }
    else if (mode == SGS_FM_W) f->ok = 1;            /* w: yoksa olusturulacak */
}
static int sgs_fexists(sgs_file_t *f) { return f->buf && f->ok; }
static void sgs_fputs(sgs_file_t *f, const char *s) {
    if (!f->buf || f->mode == SGS_FM_R) return;
    while (*s && f->len < SGS_FILE_CAP) f->buf[f->len++] = *s++;
}
static void sgs_fputc(sgs_file_t *f, char c) {
    if (!f->buf || f->mode == SGS_FM_R) return;
    if (f->len < SGS_FILE_CAP) f->buf[f->len++] = c;
}
/* bir satir oku ('\n' dahil); dosya bitince bos metin */
static void sgs_freadline(sgs_file_t *f, char *dst, unsigned long cap) {
    unsigned long n = 0;
    if (f->buf && f->mode != SGS_FM_A) {
        while (f->pos < f->len && n < cap) {
            char c = f->buf[f->pos++];
            dst[n++] = c;
            if (c == '\n') break;
        }
    }
    while (n <= cap) dst[n++] = 0;
}

/* ---- ortak satir yerlesimi: metin KELIME bazinda sarmalanip satirlara ayrilir ----
 * Kaydirmali PrntScr ve PrntScr_NumOne kullanir. Girinti korunur (tab = 4); yalnizca satira sigmayacak
 * kadar uzun tek bir kelime bolunur. Satirlar txt icinde '\0' ile ayrilir, ls[] baslangic ofsetleridir. */
#ifndef SGS_PR_MAX
#define SGS_PR_MAX 200                 /* en cok sutun */
#endif
typedef struct { char *txt; unsigned long *ls; unsigned long n, wlen, cap, maxl; } sgs_lay_t;
static void sgs_lay_free(sgs_lay_t *L) {
    if (L->txt) { sys_free(L->txt); L->txt = 0; }
    if (L->ls) { sys_free(L->ls); L->ls = 0; }
    L->n = 0;
}
static void sgs_lay_add(sgs_lay_t *L, const char *p, unsigned long len) {
    unsigned long k;
    if (L->n >= L->maxl || L->wlen + len + 1 > L->cap) return;
    L->ls[L->n++] = L->wlen;
    for (k = 0; k < len; k++) L->txt[L->wlen++] = p[k];
    L->txt[L->wlen++] = 0;
}
static const char *sgs_lay_line(const sgs_lay_t *L, unsigned long i) { return L->txt + L->ls[i]; }
static void sgs_lay_run(sgs_lay_t *L, const char *s, unsigned long n, unsigned long cols) {
    char ln[SGS_PR_MAX + 2];
    unsigned long i = 0, pend = 0, ll = 0, wl, k;
    while (i < n && L->n < L->maxl) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '\r') { i++; continue; }
        if (ch == '\n') { sgs_lay_add(L, ln, ll); ll = 0; pend = 0; i++; continue; }
        if (ch == ' ' || ch == '\t') { pend += (ch == '\t') ? 4 : 1; i++; continue; }
        wl = 0;
        while (i + wl < n && (unsigned char)s[i + wl] > ' ') wl++;
        if (ll > 0 && ll + pend + wl > cols && wl <= cols) {   /* kelime sigmiyor: alta gec */
            sgs_lay_add(L, ln, ll);
            ll = 0; pend = 0;
        }
        if (ll == 0 && wl <= cols && pend + wl > cols) pend = cols - wl;
        while (pend > 0 && ll < cols) { ln[ll++] = ' '; pend--; }
        pend = 0;
        for (k = 0; k < wl; k++) {                  /* cok uzun kelime zorunlu bolunur */
            if (ll >= cols) { sgs_lay_add(L, ln, ll); ll = 0; }
            ln[ll++] = s[i + k];
        }
        i += wl;
    }
    if (ll > 0) sgs_lay_add(L, ln, ll);
}
/* 1: tamam; 0: bellek yok. cols en cok SGS_PR_MAX olmali */
static int sgs_lay_make(sgs_lay_t *L, const char *s, unsigned long n, unsigned long cols, unsigned long maxl) {
    L->txt = 0; L->ls = 0; L->n = 0; L->wlen = 0; L->maxl = maxl;
    L->cap = 4 * n + maxl + 8;
    L->txt = (char *)sys_alloc(L->cap);
    L->ls = (unsigned long *)sys_alloc((maxl + 1) * sizeof(unsigned long));
    if (!L->txt || !L->ls) { sgs_lay_free(L); return 0; }
    sgs_lay_run(L, s, n, cols);
    return 1;
}

/* ---- PrntScr_NumOne(@dosya): numarali maddeleri (satir basinda "12." ya da "12.Metin") sirayla basar ----
 * Her cagri bir SONRAKI maddeyi basar: numarali satir + sonraki numarali satira kadar olan numarasiz
 * (devam) satirlar. Maddeler arasinda bir bos satir birakilir; madde ici satirlar bitisik gelir.
 * Numara tespiti, kelime sarmalama SONRASI olusan satirlar uzerinde yapilir ("3.14" gibi ondalik
 * sayilar numara sayilmaz). Sayac her dosya (@..) icin ayridir; open ile sifirlanir. Uygun satir
 * yoksa ya da maddeler bittiyse hicbir sey yazilmaz. */
static int sgs_no_isnum(const char *l) {
    unsigned long i = 0;
    while (l[i] >= '0' && l[i] <= '9') i++;
    return i > 0 && l[i] == '.' && !(l[i + 1] >= '0' && l[i + 1] <= '9');
}
/* pencere satirini sutun sayisina boslukla doldurarak yaz (eski yazi kalmasin) */
static void sgs_no_row(unsigned long col0, unsigned long r, const char *ln, unsigned long cols) {
    char row[SGS_PR_MAX + 2];
    unsigned long k = 0;
    while (ln[k] && k < cols) { row[k] = ln[k]; k++; }
    while (k < cols) row[k++] = ' ';
    row[cols] = 0;
    sys_con_print_at(col0, r, row, sgs_fg, sgs_bg);
}
static void sgs_prnumone(sgs_file_t *f) {
    sgs_lay_t L;
    unsigned long cols = 0, rows = 0, c = 0, r = 0, i, a = 0, b, seen = 0, done = 0;
    int found = 0, blank;
    if (!f->buf) return;
    if (sgs_win_ok) cols = sgs_win.cols; else sys_con_vp_size(&cols, &rows);
    if (cols > SGS_PR_MAX) cols = SGS_PR_MAX;
    if (cols == 0) return;
    if (!sgs_lay_make(&L, f->buf, f->len, cols, 4096)) { f->no_pick = 0; return; }
    if (f->no_pick) {                       /* n. madde: toplam madde sayisina gore basa sarar */
        unsigned long tot = 0;
        for (i = 0; i < L.n; i++) if (sgs_no_isnum(sgs_lay_line(&L, i))) tot++;
        if (tot) f->no_idx = (f->no_pick - 1) % tot;
        f->no_pick = 0;
    }
    for (i = 0; i < L.n; i++) {
        if (sgs_no_isnum(sgs_lay_line(&L, i))) {
            if (seen == f->no_idx) { a = i; found = 1; break; }
            seen++;
        }
    }
    if (!found) { sgs_lay_free(&L); return; }
    b = a + 1;
    while (b < L.n && !sgs_no_isnum(sgs_lay_line(&L, b))) b++;
    while (b > a + 1 && sgs_lay_line(&L, b - 1)[0] == 0) b--;      /* sondaki bos satirlar maddeye dahil degil */
    blank = f->no_any && f->no_epoch == sgs_clr_epoch;            /* clear()'dan sonra ilk madde bosluksuz */
    sys_con_getcursor(&c, &r);
    if (sgs_win_ok) {
        unsigned long end = sgs_win.row0 + sgs_win.rows;
        if (c < sgs_win.col0 || c >= sgs_win.col0 + sgs_win.cols || r < sgs_win.row0 || r >= end) {
            c = sgs_win.col0; r = sgs_win.row0;
        }
        if (c > sgs_win.col0) r++;                                 /* satir ortasindaysa alt satirdan basla */
        if (blank && r < end) { sgs_no_row(sgs_win.col0, r, "", cols); r++; }
        else if (blank) r++;
        for (i = a; i < b && r < end; i++, r++) {
            sgs_no_row(sgs_win.col0, r, sgs_lay_line(&L, i), cols);
            done++;
        }
        if (done) sys_con_setcursor(sgs_win.col0, r < end ? r : end - 1);
    } else {
        if (c != 0) sys_putc('\n');
        if (blank) sys_putc('\n');
        for (i = a; i < b; i++) {
            const char *ln = sgs_lay_line(&L, i);
            if (!ln[0]) { sys_putc('\n'); done++; continue; }
            sys_write(ln);
            sys_con_getcursor(&c, &r);
            if (c != 0) sys_putc('\n');                            /* tam dolan satirda konsol zaten alta gecer */
            done++;
        }
    }
    if (done) { f->no_idx++; f->no_any = 1; f->no_epoch = sgs_clr_epoch; }   /* sigmadiysa madde tuketilmez */
    sgs_lay_free(&L);
}
static void sgs_prnumone_at(sgs_file_t *f, unsigned long n) {
    if (!f->buf) return;
    f->no_pick = n ? n : 1;
    sgs_prnumone(f);
}

static int sgs_mid = -1;   /* marquee numarasi */

/* programi bitir: temizlik + sys_exit */
static void sgs_quit(void) {
    sys_kbcursor(0);
    if (sgs_mid >= 0) sys_marquee_destroy(sgs_mid);
    sys_kbd_unfocus();
    if (sgs_win_ok) sys_win_release(); else sys_hud_show();
    sys_exit(0);
}

/* ---------------- degiskenler (hepsi global) ---------------- */
static uint8_t sure;
static char flname[13];
static char sure_numstr[11];
static char flend[6];
static uint8_t quran_w;
static sgs_file_t sgs_f_sure_F;

/* ---------------- fonksiyonlar ---------------- */
static void QuranShow(void);
static void QuranMain(void);

static void QuranShow(void) {
    /* 10: PUTS sure, rand(114); */
    sure = sgs_rand(114);
    /* 11: PUTS sure_numstr, type_str(#i, sure); */
    sgs_type_str_u(sure_numstr, 10, sure);
    /* 12: PUTS flend, ".TXT"; */
    sgs_scopy(flend, 5, ".TXT");
    /* 13: PUTS flname, add_str(sure_numstr, flend, right); */
    sgs_add_str(flname, 12, sure_numstr, flend, 1);
    /* 14: open(@sure_F, flname, r, 2); */
    sgs_fopen(&sgs_f_sure_F, flname, SGS_FM_R, 1);
    /* 15: clear(); */
    sgs_clear();
    /* 16: PrntScr_NumOne(@sure_F, rand()); */
    sgs_prnumone_at(&sgs_f_sure_F, sgs_rand(0));
}

static void QuranMain(void) {
    /* 20: while (1 == 1) { */
    while (1 == 1) {
        /* 21: QuranShow(); */
        QuranShow();
        /* 22: flush quran_w; */
        quran_w = 0;
        /* 23: until (quran_w == 30) { */
        while (!(quran_w == 30)) {
            /* 24: at(41, 58); */
            sys_con_setcursor(41, 58);
            /* 25: msgv("Will Refresh In: ", #i 30 - quran_w, "  "); */
            sys_write("Will Refresh In: ");
            sgs_put_i(30 - quran_w);
            sys_write("  ");
            /* 26: sleep(1000); */
            sgs_wait_ms(1000);
            /* 27: ADD quran_w, 1; */
            quran_w += 1;
            /* 28: if (key_hit()) { */
            if (sgs_kbhit()) {
                /* 29: goto st 00; */
                sgs_quit();
            }
            SGS_YIELD();
        }
        SGS_YIELD();
    }
}

/* ---------------- program ---------------- */
void tkx_main(void) {
    tkos_fb_info_t sgs_info;

    sgs_win_ok = (sys_win_claim(1, &sgs_win) == 0);
    if (sgs_win_ok) {
        /* RIGHT pencere: baska shell penceresi bosaltildi, konsol konumlari tum ekran endeksli */
        sys_fb_fillrect(sgs_win.mx, sgs_win.my, sgs_win.mw, SGS_BANNER_H, SGS_BANNER_COL);
        sgs_mid = sys_marquee_create(sgs_win.mx, sgs_win.my, sgs_win.mw, SGS_BANNER_H,
                                     "PROGRAM - QURAN", SGS_BANNER_FG, SGS_BANNER_COL, 8);
        sys_con_setcursor(sgs_win.col0, sgs_win.row0);
    } else {              /* pencere alinamadi: tam ekran calis */
        sys_hud_hide();
        sys_fb_info(&sgs_info);
        sys_fb_fillrect(0, 0, sgs_info.w, sgs_info.h, 15);
        sys_fb_fillrect(0, 0, sgs_info.w, SGS_BANNER_H, SGS_BANNER_COL);
        sgs_mid = sys_marquee_create(0, 0, (int)sgs_info.w, SGS_BANNER_H,
                                     "PROGRAM - QURAN", SGS_BANNER_FG, SGS_BANNER_COL, 8);
        sys_con_setcursor(0, 1);
    }
    sys_con_setcolor(0, 15);
    sys_kbcursor(1);          /* varsayilan: klavye imleci acik (KbOff() ile kapanir) */

    /* 35: QuranMain(); */
    QuranMain();

    sgs_quit();
}
