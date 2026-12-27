#pragma once
#include "types.h"
#include "fat16.h"

/* SignumOS (eski adiyla TKOS/DestinyOS) - Dogrudan Cekirdek API Tablosu
 *
 * Bu sistem "ring 0 only" felsefesiyle calisir: kernel ve TKX programlari
 * AYNI CPU ayricaliginda (CPL0) ve AYNI adres uzayinda calisir. Bu yuzden
 * int 0x80 tabanli bir "syscall" katmanina (register karistirma,
 * ayri bir IDT gate'i, ayri bir assembly stub) hicbir zaman gercek
 * ihtiyac olmamisti - o katman sadece ekstra karmasiklik ve (register
 * marshalling sirasinda olusabilecek) hata riski ekliyordu.
 *
 * Bunun yerine: her TKX gorevi calismaya baslarken RDI'de bu tabloya
 * (asagidaki tkos_api_t) bir isaretci alir - exec.c, task_create'den
 * sonra t->rdi'yi ayarlar, sched_context_switch zaten rdi'yi save/restore
 * ettigi icin gorev ilk kez zamanlandiginda bu deger normal bir fonksiyon
 * argumaniymis gibi _start()'a ulasir. tkx_abi.h'deki sys_* fonksiyonlari
 * bu tablo uzerinden DOGRUDAN fonksiyon cagrisi yapar - ne interrupt var,
 * ne register karistirma, ne de "hangi sayi hangi syscall" karmasasi.
 */

typedef struct {
    int32_t x, y, w, h;
    const char *text;
    uint8_t fg, bg;
    int32_t speed_div;
} tkos_marquee_params_t;

/* LEFT/RIGHT pencere programlari icin (win_claim): pencerenin kayan yazi seridi (piksel) ve
 * metin alani (tum ekran endeksli konsol hucreleri). */
typedef struct {
    int32_t mx, my, mw, mh;
    uint32_t col0, row0, cols, rows;
} tkos_win_t;

typedef struct tkos_api {
    /* Gorev / zamanlama */
    void (*exit)(void);
    void (*sleep_ms)(uint64_t ms);
    void (*yield)(void);
    uint32_t (*getpid)(void);
    uint64_t (*uptime_ms)(void);

    /* Bellek */
    void *(*alloc)(uint64_t size);
    void (*free)(void *ptr);

    /* Klavye */
    int (*kbd_focus)(void);
    void (*kbd_unfocus)(void);
    char (*getc)(void);
    int (*kbhit)(void);

    /* Konsol (metin) */
    void (*write)(const char *s);
    void (*putc)(char c);
    void (*con_clear)(void);
    void (*con_setcolor)(uint8_t fg, uint8_t bg);
    void (*con_setcursor)(uint32_t col, uint32_t row);
    void (*con_getcursor)(uint32_t *col, uint32_t *row);

    /* Framebuffer */
    void (*fb_info)(uint32_t *w, uint32_t *h, uint32_t *bpp);
    void (*fb_putpixel)(uint32_t x, uint32_t y, uint8_t color);
    uint8_t (*fb_getpixel)(uint32_t x, uint32_t y);
    void (*fb_fillrect)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint8_t color);

    /* Fare */
    void (*mouse_state)(int32_t *x, int32_t *y, uint8_t *buttons);

    /* Ses */
    void (*snd_freq)(uint32_t hz);

    /* Rastgelelik / saat */
    uint32_t (*rand)(void);
    uint64_t (*get_rtc)(void);

    /* Dosya sistemi (drive: 0=birincil, 1=ikincil) */
    int64_t (*fsize)(uint32_t drive, const char *name);
    int64_t (*fread)(uint32_t drive, const char *name, void *buf, uint32_t cap);
    int (*fwrite)(uint32_t drive, const char *name, const void *data, uint32_t len);
    int (*fdelete)(uint32_t drive, const char *name);

    /* Masaustu / HUD */
    void (*hud_hide)(void);
    void (*hud_show)(void);

    /* Kayan yazi (marquee) */
    int (*marquee_create)(const tkos_marquee_params_t *params);
    void (*marquee_destroy)(int id);

    /* --- Asagidakiler sonradan eklendi: eski programlarin duzeni bozulmasin
     * diye tablonun SONUNA konuldu (yeni alan eklerken de hep sona ekleyin). --- */

    /* Uygulama klavye imleci: 1 = konsol imlecinde yanip sonen blok, 0 = kapali */
    void (*kbcursor)(int on);

    /* Piksel konumunda 8x8 fontla yazi (konsol imlecine/rengine dokunmaz).
     * Sadece sigan tam karakterler cizilir (maxw / 8 adet). */
    void (*fb_text)(uint32_t x, uint32_t y, const char *s,
                    uint8_t fg, uint8_t bg, uint32_t maxw);

    /* Ekrandaki (konsol alanindaki) yaziyi satir satir buf'a yazar; first_row'dan
     * onceki satirlar ve kayan yazilar alinmaz. Yazilan bayt sayisini dondurur. */
    uint32_t (*scr_text)(char *buf, uint32_t cap, uint32_t first_row);

    /* Sistem kabuguna komut gonderir (kernel_syscmd, bkz. kernel_main.c).
     * Arka plan komutlarinda 0 doner; on plan (shell'i gosteren) ve exec
     * komutlarinda basariliysa HIC DONMEZ (program sonlandirilir).
     * Reddedilirse -1 doner. */
    int (*syscmd)(const char *cmd);

    /* Son sol cift tikin konumu; donus: olay sira numarasi (her cift tikta artar) */
    uint32_t (*mouse_dclick)(int32_t *x, int32_t *y);

    /* Konsol hucresine renkli yazi (imlec ve konsol rengini degistirmeden) */
    void (*con_print_at)(uint32_t col, uint32_t row, const char *s, uint8_t fg, uint8_t bg);

    /* Konsol alaninin sol ust hucresi (tam ekranda 0,0) */
    void (*con_vp_origin)(uint32_t *col0, uint32_t *row0);

    /* Arka planda wav: kokteki 8.3 adli dosyayi (drive: 0=birincil, 1=ikincil)
     * kabuktaki wav_play gibi ayri bir gorev olarak calar ve hemen doner.
     * Calan bir wav varsa onu durdurup yenisini baslatir.
     * Doner: 0 = basladi, <0 = hata (dosya yok/dizin, gecersiz wav, ses isi mesgul). */
    int (*wav_back_play)(uint32_t drive, const char *name);

    /* Calan wav'i durdurur (calan yoksa bir sey yapmaz). */
    void (*wav_stop)(void);

    /* app("..", RENK, LEFT/RIGHT): iki kabuk penceresinden birini (side: 0 = sol, 1 = sag)
     * programa devreder: o penceredeki kabuk kapatilir, icerik bosaltilir, kayan yazisi silinir;
     * diger kabuk penceresi yerinde kalir. Konsol, tum ekran endeksli yapilir (pencere disina
     * yazmak programin sorumlulugundadir). out'a pencerenin kayan yazi seridi ve metin alani
     * yazilir. Doner: 0 = basarili, <0 = olmadi (program tam ekrana dusebilir). */
    int (*win_claim)(int side, tkos_win_t *out);

    /* Devralinan pencereyi kabuga geri verir (taze komut satiri). */
    void (*win_release)(void);

    /* Konsol alaninin (gorunum penceresinin) sutun/satir sayisi */
    void (*con_vp_size)(uint32_t *cols, uint32_t *rows);
} tkos_api_t;

extern const tkos_api_t g_tkos_api_table;

/* kernel_main.c'de tanimli kucuk yardimci fonksiyonlar - tkx_api.c
 * bunlari tablo icin kullaniyor. */
fat16_volume_t *kernel_get_volume(int drive);
uint64_t kernel_get_rtc_packed(void);
void kernel_hud_hide(void);
void kernel_hud_show(void);
int kernel_syscmd(const char *cmd);
int kernel_win_claim(int side, tkos_win_t *out);
void kernel_win_release(void);
