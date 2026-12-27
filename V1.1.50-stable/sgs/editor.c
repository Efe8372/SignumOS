/*
 * editor.c
 * SignumScript cevirici (sgsc.py) tarafindan editor.sgs dosyasindan uretildi.
 * Elle degistirmeyin: .sgs dosyasini duzenleyip yeniden cevirin.
 */
#include "tkx_abi.h"

#define sgs_kbhit() sys_kbhit()
#define sgs_getc() sys_getc()
#define SGS_YIELD() sys_yield()
#define SGS_LOOP_YIELD() do { static unsigned long t_; unsigned long n_ = sys_uptime_ms(); if (n_ - t_ >= 20) { t_ = n_; SGS_YIELD(); } } while (0)

/* ---------------- calisma zamani (runtime) yardimcilari ---------------- */
static int sgs_scmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/* sifira bolme sistemi cokertir (#DE); burada sonuc 0 olur */
static unsigned long sgs_divu32(unsigned long a, unsigned long b) {
    return b ? a / b : 0;
}
static long sgs_divi32(long a, long b) {
    if (b == 0) return 0;
    if (b == -1) return -a;
    return a / b;
}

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
    sys_con_clear();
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

/* tus gelene kadar bekler (TXT_Auto / kaydirmali PrntScr varsa beklerken onlari da isler) */
static char sgs_key_wait(void) {
#ifdef SGS_POLL
    while (!sgs_kbhit()) { SGS_YIELD(); }
#endif
    return sgs_getc();
}

static long sgs_mouse_x(void) { tkos_mouse_state_t m; sys_mouse_state(&m); return m.x; }
static long sgs_mouse_y(void) { tkos_mouse_state_t m; sys_mouse_state(&m); return m.y; }
static long sgs_mouse_btn(unsigned long mask) {
    tkos_mouse_state_t m;
    sys_mouse_state(&m);
    return (m.buttons & mask) ? 1 : 0;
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

/* programi bitir: temizlik + sys_exit */
static void sgs_quit(void) {
    sys_kbcursor(0);
    sys_kbd_unfocus();
    sys_hud_show();
    sys_exit(0);
}

/* ---------------- degiskenler (hepsi global) ---------------- */
static uint32_t i_Get;
static uint32_t i_Put;
static uint8_t v_Put;
static uint32_t i_LineStart;
static uint32_t i_LineEnd;
static uint32_t s_AtCol;
static uint32_t n_AtCol;
static uint32_t s_Down;
static uint32_t s_Up;
static uint32_t r_RowPos;
static uint32_t r_MarkRow;
static uint32_t s_MarkRow;
static uint32_t e_MarkRow;
static uint32_t r_DrawRow;
static uint32_t s_DrawRow;
static uint32_t real_DrawRow;
static uint32_t code_Note;
static uint8_t v_Insert;
static uint32_t n_Vertical;
static uint32_t down_Vertical;
static uint8_t v_Printable;
static uint8_t v_EditKey;
static uint8_t v_CmdKey;
static uint32_t BUF;
static uint32_t P;
static uint32_t LEN;
static uint32_t CUR;
static uint32_t TOP;
static uint32_t LEFT0;
static uint32_t WANT;
static uint32_t CMD_MODE;
static uint32_t CMD_N;
static uint32_t NAME_N;
static uint32_t DIRTY;
static uint32_t ASKED;
static uint32_t OLDB;
static uint32_t SEL_A;
static uint32_t SEL_B;
static uint32_t CLIP;
static uint32_t CLIP_N;
static char ONE[4];
static uint8_t KEY;
static char CMD[41];
static uint32_t HADNAME;
static char NAME[21];
static char ROW[82];
static uint32_t a_Get;
static uint8_t v_Get;
static uint32_t a_Put;
static uint32_t go_LineStart;
static uint32_t go_LineEnd;
static uint32_t e_AtCol;
static uint32_t e_Down;
static uint32_t s_RowPos;
static uint32_t k_RowPos;
static uint32_t s_CurRow;
static uint32_t t_CurRow;
static uint32_t r_CurRow;
static uint32_t r_SelVisible;
static uint32_t s_SelVisible;
static uint32_t e_SelVisible;
static uint32_t lo_SelVisible;
static uint32_t hi_SelVisible;
static uint32_t real_SelVisible;
static uint32_t found_SelVisible;
static uint32_t k_MarkRow;
static uint32_t q_MarkRow;
static uint8_t v_MarkRow;
static uint32_t k_DrawRow;
static uint32_t e_DrawRow;
static uint32_t q_DrawRow;
static uint8_t v_DrawRow;
static uint32_t r_DrawAll;
static uint32_t s_DrawAll;
static uint32_t real_DrawAll;
static uint32_t c_PlaceCursor;
static uint32_t r_PlaceCursor;
static uint32_t moved_Follow;
static uint32_t c_Follow;
static uint32_t t_Follow;
static uint32_t i_Insert;
static uint32_t i_Erase;
static uint32_t i_CopySel;
static uint32_t n_CopySel;
static uint32_t a_CopySel;
static uint8_t v_CopySel;
static uint32_t i_Paste;
static uint32_t a_Paste;
static uint8_t v_Paste;
static uint32_t s_Vertical;
static uint32_t k_Vertical;
static uint32_t full_EditKey;
static uint32_t keep_EditKey;
static uint32_t r_EditKey;
static uint32_t edit_EditKey;
static uint32_t wipe_EditKey;
static char c_Load[2];
static uint32_t go_Load;
static uint32_t n_Load;
static uint8_t v_Load;
static uint32_t i_Save;
static uint32_t n_Save;
static uint32_t go_Save;
static char c_Save[2];
static uint32_t i_RunCmd;
static uint32_t n_RunCmd;
static uint32_t go_RunCmd;
static uint32_t had_RunCmd;
static uint32_t warn_RunCmd;
static uint32_t k_PasteCmd;
static uint32_t go_PasteCmd;
static uint32_t a_PasteCmd;
static uint8_t v_PasteCmd;
static uint32_t col_Click;
static uint32_t r_Click;
static uint32_t p_Click;
static uint32_t out_Click;
static sgs_file_t sgs_f_f;

/* ---------------- fonksiyonlar ---------------- */
static uint8_t Get(uint32_t i_Get_p);
static void Put(uint32_t i_Put_p, uint8_t v_Put_p);
static uint32_t LineStart(uint32_t i_LineStart_p);
static uint32_t LineEnd(uint32_t i_LineEnd_p);
static uint32_t AtCol(uint32_t s_AtCol_p, uint32_t n_AtCol_p);
static uint32_t Down(uint32_t s_Down_p);
static uint32_t Up(uint32_t s_Up_p);
static uint32_t RowPos(uint32_t r_RowPos_p);
static uint32_t CurRow(void);
static uint32_t HasSel(void);
static void ClearSel(void);
static uint32_t SelVisible(void);
static void MarkRow(uint32_t r_MarkRow_p, uint32_t s_MarkRow_p, uint32_t e_MarkRow_p);
static void DrawRow(uint32_t r_DrawRow_p, uint32_t s_DrawRow_p, uint32_t real_DrawRow_p);
static void DrawAll(void);
static void PlaceCursor(void);
static uint32_t Follow(void);
static void Prompt(void);
static void Note(uint32_t code_Note_p);
static void Insert(uint8_t v_Insert_p);
static void Erase(void);
static void CopySel(void);
static void Paste(void);
static void Vertical(uint32_t n_Vertical_p, uint32_t down_Vertical_p);
static uint32_t Printable(uint8_t v_Printable_p);
static void EditKey(uint8_t v_EditKey_p);
static void Load(void);
static void Save(void);
static void RunCmd(void);
static void DrawCmd(void);
static void PasteCmd(void);
static void CmdKey(uint8_t v_CmdKey_p);
static void Click(void);

static uint8_t Get(uint32_t i_Get_p) {
    i_Get = i_Get_p;
    a_Get = BUF + i_Get;
    v_Get = *(volatile uint8_t *)(uintptr_t)a_Get;
    return v_Get;
    return 0;
}

static void Put(uint32_t i_Put_p, uint8_t v_Put_p) {
    i_Put = i_Put_p;
    v_Put = v_Put_p;
    a_Put = BUF + i_Put;
    (*(volatile uint8_t *)(uintptr_t)a_Put) = v_Put;
}

static uint32_t LineStart(uint32_t i_LineStart_p) {
    i_LineStart = i_LineStart_p;
    go_LineStart = 1;
    while (go_LineStart == 1) {
        if (i_LineStart == 0) {
            go_LineStart = 0;
        } else if (Get(i_LineStart - 1) == 10) {
            go_LineStart = 0;
        } else {
            i_LineStart = i_LineStart - 1;
        }
        SGS_LOOP_YIELD();
    }
    return i_LineStart;
    return 0;
}

static uint32_t LineEnd(uint32_t i_LineEnd_p) {
    i_LineEnd = i_LineEnd_p;
    go_LineEnd = 1;
    while (go_LineEnd == 1) {
        if (i_LineEnd >= LEN) {
            go_LineEnd = 0;
        } else if (Get(i_LineEnd) == 10) {
            go_LineEnd = 0;
        } else {
            i_LineEnd++;
        }
        SGS_LOOP_YIELD();
    }
    return i_LineEnd;
    return 0;
}

static uint32_t AtCol(uint32_t s_AtCol_p, uint32_t n_AtCol_p) {
    s_AtCol = s_AtCol_p;
    n_AtCol = n_AtCol_p;
    e_AtCol = LineEnd(s_AtCol);
    if ((s_AtCol + n_AtCol) < e_AtCol) {
        return s_AtCol + n_AtCol;
    }
    return e_AtCol;
    return 0;
}

static uint32_t Down(uint32_t s_Down_p) {
    s_Down = s_Down_p;
    e_Down = LineEnd(s_Down);
    if (e_Down < LEN) {
        return e_Down + 1;
    }
    return s_Down;
    return 0;
}

static uint32_t Up(uint32_t s_Up_p) {
    s_Up = s_Up_p;
    if (s_Up == 0) {
        return 0;
    }
    return LineStart(s_Up - 1);
    return 0;
}

static uint32_t RowPos(uint32_t r_RowPos_p) {
    r_RowPos = r_RowPos_p;
    s_RowPos = TOP;
    k_RowPos = 0;
    while (k_RowPos < r_RowPos) {
        s_RowPos = Down(s_RowPos);
        k_RowPos++;
        SGS_LOOP_YIELD();
    }
    return s_RowPos;
    return 0;
}

static uint32_t CurRow(void) {
    t_CurRow = LineStart(CUR);
    s_CurRow = TOP;
    r_CurRow = 0;
    while (s_CurRow < t_CurRow) {
        s_CurRow = Down(s_CurRow);
        r_CurRow++;
        SGS_LOOP_YIELD();
    }
    return r_CurRow;
    return 0;
}

static uint32_t HasSel(void) {
    if (SEL_B > SEL_A) {
        return 1;
    }
    return 0;
    return 0;
}

static void ClearSel(void) {
    SEL_A = 0;
    SEL_B = 0;
}

static uint32_t SelVisible(void) {
    s_SelVisible = TOP;
    r_SelVisible = 0;
    real_SelVisible = 1;
    found_SelVisible = 0;
    while (r_SelVisible < 59) {
        if (real_SelVisible == 1) {
            e_SelVisible = LineEnd(s_SelVisible);
            lo_SelVisible = s_SelVisible + LEFT0;
            hi_SelVisible = lo_SelVisible + 79;
            if (hi_SelVisible > (e_SelVisible + 1)) {
                hi_SelVisible = e_SelVisible + 1;
            }
            if (hi_SelVisible > SEL_B) {
                hi_SelVisible = SEL_B;
            }
            if (lo_SelVisible < SEL_A) {
                lo_SelVisible = SEL_A;
            }
            if (lo_SelVisible < hi_SelVisible) {
                found_SelVisible = 1;
            }
            if (e_SelVisible < LEN) {
                s_SelVisible = e_SelVisible + 1;
            } else {
                real_SelVisible = 0;
            }
        }
        r_SelVisible++;
        SGS_LOOP_YIELD();
    }
    return found_SelVisible;
    return 0;
}

static void MarkRow(uint32_t r_MarkRow_p, uint32_t s_MarkRow_p, uint32_t e_MarkRow_p) {
    r_MarkRow = r_MarkRow_p;
    s_MarkRow = s_MarkRow_p;
    e_MarkRow = e_MarkRow_p;
    k_MarkRow = 0;
    q_MarkRow = s_MarkRow + LEFT0;
    sgs_color(0 /* BLACK */, 17 /* AMBER */);
    while (k_MarkRow < 79) {
        if (q_MarkRow < e_MarkRow) {
            if (q_MarkRow >= SEL_A) {
                if (q_MarkRow < SEL_B) {
                    v_MarkRow = Get(q_MarkRow);
                    if (v_MarkRow < 32) {
                        v_MarkRow = 32;
                    }
                    ONE[0] = v_MarkRow;
                    ONE[1] = 0;
                    sys_con_setcursor(k_MarkRow, r_MarkRow);
                    sys_write(ONE);
                }
            }
        }
        k_MarkRow++;
        q_MarkRow++;
        SGS_LOOP_YIELD();
    }
    sgs_color(0 /* BLACK */, 15 /* WHITE */);
}

static void DrawRow(uint32_t r_DrawRow_p, uint32_t s_DrawRow_p, uint32_t real_DrawRow_p) {
    r_DrawRow = r_DrawRow_p;
    s_DrawRow = s_DrawRow_p;
    real_DrawRow = real_DrawRow_p;
    e_DrawRow = 0;
    q_DrawRow = 0;
    if (real_DrawRow == 1) {
        e_DrawRow = LineEnd(s_DrawRow);
        q_DrawRow = s_DrawRow + LEFT0;
    }
    k_DrawRow = 0;
    while (k_DrawRow < 79) {
        v_DrawRow = 32;
        if (q_DrawRow < e_DrawRow) {
            v_DrawRow = Get(q_DrawRow);
        }
        if (v_DrawRow < 32) {
            v_DrawRow = 32;
        }
        ROW[(k_DrawRow + 1) - 1] = v_DrawRow;
        k_DrawRow++;
        q_DrawRow++;
        SGS_LOOP_YIELD();
    }
    ROW[79] = 0;
    sgs_color(0 /* BLACK */, 15 /* WHITE */);
    sys_con_setcursor(0, r_DrawRow);
    sys_write(ROW);
    if (HasSel() == 1) {
        if (real_DrawRow == 1) {
            MarkRow(r_DrawRow, s_DrawRow, e_DrawRow);
        }
    }
}

static void DrawAll(void) {
    s_DrawAll = TOP;
    real_DrawAll = 1;
    r_DrawAll = 0;
    while (r_DrawAll < 59) {
        DrawRow(r_DrawAll, s_DrawAll, real_DrawAll);
        if (real_DrawAll == 1) {
            if (LineEnd(s_DrawAll) < LEN) {
                s_DrawAll = LineEnd(s_DrawAll) + 1;
            } else {
                real_DrawAll = 0;
            }
        }
        r_DrawAll++;
        SGS_LOOP_YIELD();
    }
}

static void PlaceCursor(void) {
    c_PlaceCursor = (CUR - LineStart(CUR)) - LEFT0;
    r_PlaceCursor = CurRow();
    sgs_color(0 /* BLACK */, 15 /* WHITE */);
    sys_con_setcursor(c_PlaceCursor, r_PlaceCursor);
}

static uint32_t Follow(void) {
    moved_Follow = 0;
    t_Follow = LineStart(CUR);
    if (t_Follow < TOP) {
        TOP = t_Follow;
        moved_Follow = 1;
    }
    while (CurRow() > 58) {
        TOP = Down(TOP);
        moved_Follow = 1;
        SGS_LOOP_YIELD();
    }
    c_Follow = CUR - t_Follow;
    if (c_Follow < LEFT0) {
        LEFT0 = c_Follow;
        moved_Follow = 1;
    }
    if (c_Follow > (LEFT0 + 78)) {
        LEFT0 = c_Follow - 78;
        moved_Follow = 1;
    }
    return moved_Follow;
    return 0;
}

static void Prompt(void) {
    sys_fb_fillrect(0, 472, 640, 8, 1 /* NAVY */);
    sgs_color(15 /* WHITE */, 1 /* NAVY */);
    sys_con_setcursor(0, 59);
    sys_write("CmdLine: ");
    CMD_N = 0;
    CMD[0] = 0;
}

static void Note(uint32_t code_Note_p) {
    code_Note = code_Note_p;
    sgs_color(14 /* YELLOW */, 1 /* NAVY */);
    sys_con_setcursor(45, 59);
    if (code_Note == 1) {
        sys_write("Kaydedildi");
    } else if (code_Note == 2) {
        sys_write("KAYIT BASARISIZ!");
    } else if (code_Note == 3) {
        sys_write("Once: edit DOSYA");
    } else if (code_Note == 4) {
        sys_write("Dosya cok buyuk (16K)");
    } else if (code_Note == 5) {
        sys_write("Kaydedilmedi! Tekrar gir");
    } else if (code_Note == 6) {
        sys_write("Bilinmeyen komut");
    }
    sgs_color(15 /* WHITE */, 1 /* NAVY */);
    sys_con_setcursor(9, 59);
}

static void Insert(uint8_t v_Insert_p) {
    v_Insert = v_Insert_p;
    if (LEN < 16383) {
        i_Insert = LEN;
        while (i_Insert > CUR) {
            Put(i_Insert, Get(i_Insert - 1));
            i_Insert = i_Insert - 1;
            SGS_LOOP_YIELD();
        }
        Put(CUR, v_Insert);
        LEN++;
        CUR++;
        DIRTY = 1;
        ASKED = 0;
    }
}

static void Erase(void) {
    if (CUR > 0) {
        CUR = CUR - 1;
        i_Erase = CUR;
        while ((i_Erase + 1) < LEN) {
            Put(i_Erase, Get(i_Erase + 1));
            i_Erase++;
            SGS_LOOP_YIELD();
        }
        LEN = LEN - 1;
        if (TOP > LEN) {
            TOP = LEN;
        }
        TOP = LineStart(TOP);
        DIRTY = 1;
        ASKED = 0;
    }
}

static void CopySel(void) {
    i_CopySel = SEL_A;
    n_CopySel = 0;
    while (i_CopySel < SEL_B) {
        a_CopySel = CLIP + n_CopySel;
        v_CopySel = Get(i_CopySel);
        (*(volatile uint8_t *)(uintptr_t)a_CopySel) = v_CopySel;
        n_CopySel++;
        i_CopySel++;
        SGS_LOOP_YIELD();
    }
    CLIP_N = n_CopySel;
}

static void Paste(void) {
    ClearSel();
    if ((LEN + CLIP_N) < 16384) {
        i_Paste = LEN;
        while (i_Paste > CUR) {
            i_Paste = i_Paste - 1;
            Put(i_Paste + CLIP_N, Get(i_Paste));
            SGS_LOOP_YIELD();
        }
        i_Paste = 0;
        while (i_Paste < CLIP_N) {
            a_Paste = CLIP + i_Paste;
            v_Paste = *(volatile uint8_t *)(uintptr_t)a_Paste;
            Put(CUR + i_Paste, v_Paste);
            i_Paste++;
            SGS_LOOP_YIELD();
        }
        LEN = LEN + CLIP_N;
        CUR = CUR + CLIP_N;
        DIRTY = 1;
        ASKED = 0;
    } else {
        Note(4);
    }
}

static void Vertical(uint32_t n_Vertical_p, uint32_t down_Vertical_p) {
    n_Vertical = n_Vertical_p;
    down_Vertical = down_Vertical_p;
    s_Vertical = LineStart(CUR);
    k_Vertical = 0;
    while (k_Vertical < n_Vertical) {
        if (down_Vertical == 1) {
            s_Vertical = Down(s_Vertical);
        } else {
            s_Vertical = Up(s_Vertical);
        }
        k_Vertical++;
        SGS_LOOP_YIELD();
    }
    CUR = AtCol(s_Vertical, WANT);
}

static uint32_t Printable(uint8_t v_Printable_p) {
    v_Printable = v_Printable_p;
    if (v_Printable < 32) {
        return 0;
    }
    if (v_Printable == 127) {
        return 0;
    }
    if (v_Printable >= 176) {
        if (v_Printable <= 184) {
            return 0;
        }
    }
    return 1;
    return 0;
}

static void EditKey(uint8_t v_EditKey_p) {
    v_EditKey = v_EditKey_p;
    full_EditKey = 0;
    keep_EditKey = 0;
    wipe_EditKey = 0;
    edit_EditKey = Printable(v_EditKey);
    if (v_EditKey >= 8) {
        if (v_EditKey <= 10) {
            edit_EditKey = 1;
        }
    }
    if (edit_EditKey == 1) {
        if (HasSel() == 1) {
            ClearSel();
            wipe_EditKey = 1;
        }
    }
    if (v_EditKey == 176) {
        Vertical(1, 0);
        keep_EditKey = 1;
    } else if (v_EditKey == 177) {
        Vertical(1, 1);
        keep_EditKey = 1;
    } else if (v_EditKey == 178) {
        Vertical(58, 0);
        keep_EditKey = 1;
    } else if (v_EditKey == 179) {
        Vertical(58, 1);
        keep_EditKey = 1;
    } else if (v_EditKey == 180) {
        CUR = LineStart(CUR);
    } else if (v_EditKey == 181) {
        CUR = LineEnd(CUR);
    } else if (v_EditKey == 182) {
        if (CUR > 0) {
            CUR = CUR - 1;
        }
    } else if (v_EditKey == 183) {
        if (CUR < LEN) {
            CUR++;
        }
    } else if (v_EditKey == 184) {
        if (CUR < LEN) {
            full_EditKey = 2;
            if (HasSel() == 0) {
                SEL_A = CUR;
            } else if (SEL_B != CUR) {
                SEL_A = CUR;
                full_EditKey = 1;
            }
            CUR++;
            SEL_B = CUR;
        }
    } else if (v_EditKey == 3) {
        if (HasSel() == 1) {
            CopySel();
            ClearSel();
            full_EditKey = 1;
        }
    } else if (v_EditKey == 16) {
        if (CLIP_N > 0) {
            Paste();
            full_EditKey = 1;
        }
    } else if (v_EditKey == 8) {
        if (CUR > 0) {
            if (Get(CUR - 1) == 10) {
                full_EditKey = 1;
            }
            Erase();
            if (full_EditKey == 0) {
                full_EditKey = 2;
            }
        }
    } else if (v_EditKey == 10) {
        Insert(10);
        full_EditKey = 1;
    } else if (v_EditKey == 9) {
        Insert(32);
        Insert(32);
        Insert(32);
        Insert(32);
        full_EditKey = 2;
    } else if (Printable(v_EditKey) == 1) {
        Insert(v_EditKey);
        full_EditKey = 2;
    }
    if (Follow() == 1) {
        full_EditKey = 1;
    }
    if (wipe_EditKey == 1) {
        full_EditKey = 1;
    }
    if (HasSel() == 1) {
        if (SelVisible() == 0) {
            ClearSel();
        }
    }
    if (full_EditKey == 1) {
        DrawAll();
    } else if (full_EditKey == 2) {
        r_EditKey = CurRow();
        DrawRow(r_EditKey, LineStart(CUR), 1);
    }
    if (keep_EditKey == 0) {
        WANT = CUR - LineStart(CUR);
    }
    PlaceCursor();
}

static void Load(void) {
    n_Load = 0;
    ClearSel();
    sgs_fopen(&sgs_f_f, NAME, SGS_FM_R, 0);
    if (sgs_fexists(&sgs_f_f)) {
        go_Load = 1;
        while (go_Load == 1) {
            sgs_freadline(&sgs_f_f, c_Load, 1);
            v_Load = c_Load[0];
            if (v_Load == 0) {
                go_Load = 0;
            } else if (n_Load >= 16383) {
                go_Load = 2;
            } else {
                Put(n_Load, v_Load);
                n_Load++;
            }
            SGS_LOOP_YIELD();
        }
        sgs_fclose(&sgs_f_f);
        if (go_Load == 2) {
            n_Load = 0;
            NAME_N = 0;
            NAME[0] = 0;
            Note(4);
        }
        LEN = n_Load;
        DIRTY = 0;
    } else {
        sgs_fclose(&sgs_f_f);
        go_Load = 0;
        if (HADNAME == 1) {
            go_Load = 1;
        }
        if (DIRTY == 0) {
            go_Load = 1;
        }
        if (go_Load == 1) {
            LEN = 0;
            DIRTY = 0;
        }
    }
    CUR = 0;
    TOP = 0;
    LEFT0 = 0;
    WANT = 0;
    DrawAll();
}

static void Save(void) {
    if (NAME_N == 0) {
        Note(3);
    } else {
        sgs_fopen(&sgs_f_f, NAME, SGS_FM_A, 0);
        i_Save = 0;
        while (i_Save < LEN) {
            c_Save[0] = Get(i_Save);
            sgs_fputs(&sgs_f_f, c_Save);
            i_Save++;
            SGS_LOOP_YIELD();
        }
        sgs_fclose(&sgs_f_f);
        sgs_fopen(&sgs_f_f, NAME, SGS_FM_R, 0);
        n_Save = 0;
        if (sgs_fexists(&sgs_f_f)) {
            go_Save = 1;
            while (go_Save == 1) {
                sgs_freadline(&sgs_f_f, c_Save, 1);
                if (c_Save[0] == 0) {
                    go_Save = 0;
                } else {
                    n_Save++;
                }
                SGS_LOOP_YIELD();
            }
            if (n_Save == LEN) {
                DIRTY = 0;
                Note(1);
            } else {
                Note(2);
            }
        } else {
            Note(2);
        }
        sgs_fclose(&sgs_f_f);
    }
}

static void RunCmd(void) {
    n_RunCmd = CMD_N;
    go_RunCmd = 0;
    if (n_RunCmd > 5) {
        if (CMD[0] == 101) {
            if (CMD[1] == 100) {
                if (CMD[2] == 105) {
                    if (CMD[3] == 116) {
                        if (CMD[4] == 32) {
                            go_RunCmd = 1;
                        }
                    }
                }
            }
        }
    }
    warn_RunCmd = 0;
    if (ASKED == 0) {
        if (DIRTY == 1) {
            warn_RunCmd = 1;
        }
    }
    if (go_RunCmd == 1) {
        had_RunCmd = NAME_N;
        if (had_RunCmd == 0) {
            warn_RunCmd = 0;
        }
        if (warn_RunCmd == 1) {
            Prompt();
            ASKED = 1;
            Note(5);
        } else {
            had_RunCmd = NAME_N;
            i_RunCmd = 5;
            NAME_N = 0;
            while (i_RunCmd < n_RunCmd) {
                if (CMD[(i_RunCmd + 1) - 1] != 32) {
                    if (NAME_N < 15) {
                        NAME[(NAME_N + 1) - 1] = CMD[(i_RunCmd + 1) - 1];
                        NAME_N++;
                    }
                }
                i_RunCmd++;
                SGS_LOOP_YIELD();
            }
            NAME[(NAME_N + 1) - 1] = 0;
            Prompt();
            HADNAME = 0;
            if (had_RunCmd > 0) {
                HADNAME = 1;
            }
            ASKED = 0;
            Load();
            sgs_color(15 /* WHITE */, 1 /* NAVY */);
            sys_con_setcursor(9, 59);
        }
    } else if (sgs_scmp(CMD, "save") == 0) {
        Prompt();
        Save();
    } else if (sgs_scmp(CMD, "exit") == 0) {
        if (warn_RunCmd == 1) {
            Prompt();
            ASKED = 1;
            Note(5);
        } else {
            sgs_quit();
        }
    } else {
        Prompt();
        if (n_RunCmd > 0) {
            Note(6);
        }
    }
}

static void DrawCmd(void) {
    sgs_color(15 /* WHITE */, 1 /* NAVY */);
    sys_con_setcursor(9, 59);
    sys_write(CMD);
    sys_write(" ");
    sys_con_setcursor(9 + CMD_N, 59);
}

static void PasteCmd(void) {
    k_PasteCmd = 0;
    go_PasteCmd = 1;
    if (CMD_N == 0) {
        sys_fb_fillrect(72, 472, 568, 8, 1 /* NAVY */);
    }
    while (go_PasteCmd == 1) {
        if (k_PasteCmd >= CLIP_N) {
            go_PasteCmd = 0;
        } else if (CMD_N >= 34) {
            go_PasteCmd = 0;
        } else {
            a_PasteCmd = CLIP + k_PasteCmd;
            v_PasteCmd = *(volatile uint8_t *)(uintptr_t)a_PasteCmd;
            if (v_PasteCmd == 10) {
                go_PasteCmd = 0;
            } else if (v_PasteCmd >= 32) {
                if (v_PasteCmd < 127) {
                    CMD[(CMD_N + 1) - 1] = v_PasteCmd;
                    CMD_N++;
                    CMD[(CMD_N + 1) - 1] = 0;
                }
            }
            k_PasteCmd++;
        }
        SGS_LOOP_YIELD();
    }
    DrawCmd();
}

static void CmdKey(uint8_t v_CmdKey_p) {
    v_CmdKey = v_CmdKey_p;
    if (v_CmdKey == 10) {
        RunCmd();
    } else if (v_CmdKey == 16) {
        if (CLIP_N > 0) {
            PasteCmd();
        }
    } else if (v_CmdKey == 8) {
        if (CMD_N > 0) {
            CMD_N = CMD_N - 1;
            CMD[(CMD_N + 1) - 1] = 0;
            DrawCmd();
        }
    } else if (v_CmdKey >= 32) {
        if (v_CmdKey >= 127) {
            return;
        }
        if (CMD_N >= 34) {
            return;
        }
        if (CMD_N == 0) {
            sys_fb_fillrect(72, 472, 568, 8, 1 /* NAVY */);
        }
        CMD[(CMD_N + 1) - 1] = v_CmdKey;
        CMD_N++;
        CMD[(CMD_N + 1) - 1] = 0;
        DrawCmd();
    }
}

static void Click(void) {
    if (sgs_mouse_y() >= 472) {
        if (HasSel() == 1) {
            ClearSel();
            DrawAll();
        }
        CMD_MODE = 1;
        Prompt();
    } else if (CMD_MODE == 1) {
        CMD_MODE = 0;
        Prompt();
        PlaceCursor();
    } else {
        col_Click = sgs_divi32(sgs_mouse_x(), 8);
        r_Click = sgs_divi32(sgs_mouse_y(), 8);
        p_Click = AtCol(RowPos(r_Click), LEFT0 + col_Click);
        out_Click = 0;
        if (HasSel() == 1) {
            if (p_Click < SEL_A) {
                out_Click = 1;
            }
            if (p_Click >= SEL_B) {
                out_Click = 1;
            }
        }
        if (out_Click == 1) {
            ClearSel();
        }
        CUR = p_Click;
        if (Follow() == 1) {
            out_Click = 1;
        }
        if (HasSel() == 1) {
            if (SelVisible() == 0) {
                ClearSel();
            }
        }
        if (out_Click == 1) {
            DrawAll();
        }
        WANT = CUR - LineStart(CUR);
        PlaceCursor();
    }
}

/* ---------------- program ---------------- */
void tkx_main(void) {
    tkos_fb_info_t sgs_info;

    sys_hud_hide();
    sys_fb_info(&sgs_info);
    sys_fb_fillrect(0, 0, sgs_info.w, sgs_info.h, 15);
    sys_con_setcursor(0, 0);
    sys_con_setcolor(0, 15);
    sys_kbcursor(1);          /* varsayilan: klavye imleci acik (KbOff() ile kapanir) */

    BUF = (uint32_t)(uintptr_t)sys_alloc(16384);
    if (BUF == 0) {
        sgs_quit();
    }
    CLIP = (uint32_t)(uintptr_t)sys_alloc(16384);
    if (CLIP == 0) {
        sgs_quit();
    }
    sgs_color(0 /* BLACK */, 15 /* WHITE */);
    sgs_clear();
    Prompt();
    PlaceCursor();
    while (1 == 1) {
        if (sgs_kbhit()) {
            KEY = sgs_key_wait();
            if (CMD_MODE == 1) {
                CmdKey(KEY);
            } else {
                EditKey(KEY);
            }
        }
        if (sgs_mouse_btn(TKOS_MOUSE_BTN_LEFT)) {
            if (OLDB == 0) {
                Click();
            }
            OLDB = 1;
        } else {
            OLDB = 0;
        }
        sgs_wait_ms(5);
        SGS_LOOP_YIELD();
    }

    sgs_quit();
}
