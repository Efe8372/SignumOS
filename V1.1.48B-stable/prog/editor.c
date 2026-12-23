/*
 * editor.c
 * SignumScript cevirici (sgsc.py) tarafindan editor.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define SGS_BANNER_H 8

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
static void sgs_zero(void *p, unsigned long n) {
    volatile unsigned char *q = (volatile unsigned char *)p;
    while (n--) *q++ = 0;
}

static unsigned long sgs_slen(const char *s) {
    unsigned long n = 0;
    while (s[n]) n++;
    return n;
}

static int sgs_scmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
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

static int sgs_mid = -1;   /* marquee numarasi */

/* programi bitir: temizlik + sys_exit */
static void sgs_quit(void) {
    if (sgs_mid >= 0) sys_marquee_destroy(sgs_mid);
    sys_kbd_unfocus();
    sys_hud_show();
    sys_exit(0);
}

/* ---------------- degiskenler (hepsi global) ---------------- */
static char NOTE_DAT[12];
static char NOTE_CMD[6];
static char NOTE_TXT[5001];
static char NOTE_FNM[21];
static sgs_file_t sgs_f_nt_fl;

/* ---------------- fonksiyonlar ---------------- */
static void nts_Main(void);

static void nts_Main(void) {
    /* 11: flush NOTE_CMD; */
    sgs_zero(NOTE_CMD, sizeof(NOTE_CMD));
    /* 12: flush NOTE_DAT; */
    sgs_zero(NOTE_DAT, sizeof(NOTE_DAT));
    /* 13: flush NOTE_TXT; */
    sgs_zero(NOTE_TXT, sizeof(NOTE_TXT));
    /* 14: flush NOTE_FNM; */
    sgs_zero(NOTE_FNM, sizeof(NOTE_FNM));
    /* 15: msgv("Welcome to EDITOR!\n"); */
    sys_write("Welcome to EDITOR!\n");
    /* 16: msgv("x for Exit, a for New File\n"); */
    sys_write("x for Exit, a for New File\n");
    /* 17: PUTS NOTE_CMD, readv("> "); */
    sgs_readv(NOTE_CMD, 5, "> ");
    /* 18: PUTS NOTE_CMD[vlen(NOTE_CMD)], "\00"; */
    NOTE_CMD[(sgs_slen(NOTE_CMD)) - 1] = '\000';
    /* 19: if (vcmp(NOTE_CMD, "x") == 0) { */
    if (sgs_scmp(NOTE_CMD, "x") == 0) {
        /* 20: goto st 00; */
        sgs_quit();
    } else if (sgs_scmp(NOTE_CMD, "a") == 0) {
        /* 23: PUTS NOTE_FNM, readv("Filename(ABC.TXT): "); */
        sgs_readv(NOTE_FNM, 20, "Filename(ABC.TXT): ");
        /* 24: PUTS NOTE_FNM[vlen(NOTE_FNM)], "\00"; */
        NOTE_FNM[(sgs_slen(NOTE_FNM)) - 1] = '\000';
        /* 25: PUTS NOTE_DAT, readv("Date: "); */
        sgs_readv(NOTE_DAT, 11, "Date: ");
        /* 26: if (NOTE_DAT[vlen(NOTE_DAT)] == "\n") { */
        if (NOTE_DAT[(sgs_slen(NOTE_DAT)) - 1] == '\n') {
            /* 27: PUTS NOTE_DAT[vlen(NOTE_DAT)], "\00"; */
            NOTE_DAT[(sgs_slen(NOTE_DAT)) - 1] = '\000';
        }
        /* 29: PUTS NOTE_TXT, readv("Not yazin:> "); */
        sgs_readv(NOTE_TXT, 5000, "Not yazin:> ");
        /* 30: open(@nt_fl, #s NOTE_FNM, w); */
        sgs_fopen(&sgs_f_nt_fl, NOTE_FNM, SGS_FM_W, 0);
        /* 31: fmsg(@nt_fl, #s NOTE_DAT); */
        sgs_fputs(&sgs_f_nt_fl, NOTE_DAT);
        /* 32: fmsg(@nt_fl, "\n"); */
        sgs_fputs(&sgs_f_nt_fl, "\n");
        /* 33: fmsg(@nt_fl, #s NOTE_TXT); */
        sgs_fputs(&sgs_f_nt_fl, NOTE_TXT);
        /* 34: close(@nt_fl); */
        sgs_fclose(&sgs_f_nt_fl);
        /* 35: msgv("Basarili.\n"); */
        sys_write("Basarili.\n");
        /* 36: sleep(3000); */
        sys_sleep_ms(3000);
        /* 37: goto st 00; */
        sgs_quit();
    }
}

/* ---------------- program ---------------- */
void tkx_main(void) {
    tkos_fb_info_t sgs_info;

    sys_hud_hide();
    sys_fb_info(&sgs_info);
    sys_fb_fillrect(0, 0, sgs_info.w, sgs_info.h, 15);
    sys_fb_fillrect(0, 0, sgs_info.w, SGS_BANNER_H, 10);
    sgs_mid = sys_marquee_create(0, 0, (int)sgs_info.w, SGS_BANNER_H,
                                 "PROGRAM - EDITOR", 15, 10, 8);
    sys_con_setcursor(0, 1);
    sys_con_setcolor(0, 15);

    /* 8: nts_Main(); */
    nts_Main();

    sgs_quit();
}
