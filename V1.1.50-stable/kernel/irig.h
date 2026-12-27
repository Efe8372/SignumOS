#pragma once
#include "types.h"

/*
 * IRIG-B120 ses uretici (1 kHz genlik modulasyonlu tasiyici).
 *
 * Bir cerceve = 1 saniye = 100 eleman x 10 ms. Her eleman 1 kHz tasiyicinin
 * 10 periyodudur; ilk kisim YUKSEK, kalan kisim ALCAK genlikte (oran ~3.3:1):
 *     sifir (0)            2 ms yuksek
 *     bir   (1)            5 ms yuksek
 *     isaretci (P0..P9,Pr) 8 ms yuksek
 * Tasiyici elemanin basinda faz 0'dadir; genlik degisimleri periyot sinirinda
 * (sifir gecisinde) olur, yani sese tik/cizirti girmez.
 *
 * Cerceve icerigi (eleman indeksi):
 *     0           Pr (cerceve referans isaretcisi)
 *     1-4, 6-8    saniye   BCD (birler 1,2,4,8 / onlar 10,20,40)
 *     10-13,15-17 dakika   BCD
 *     20-23,25-26 saat     BCD
 *     30-33,35-38,40-41   yilin gunu (1..366) BCD
 *     50-53,55-58 YIL (son iki hane) BCD  (IEEE 1344 kontrol islevi duzeni)
 *     80-88,90-96 SBS: gun icindeki saniye (0..86399), 17 bit, LSB once
 *     9,19,...,89 P1..P9,  99 = P0 (isaretciler)
 *     kalan elemanlar 0 (kullanilmayan bitler, ayirici 5/14/24/34/54)
 * Cerceve, kodladigi saniyenin BASINDA (Pr'nin yukselen kenari) baslar.
 * Saat degeri RTC'den oldugu gibi alinir (cekirdek saat dilimi donusumu yapmaz).
 */

#define IRIG_ELEMENTS 100
#define IRIG_ZERO 0
#define IRIG_ONE  1
#define IRIG_MARK 2

#define IRIG_SEG_FRAMES 480     /* bir eleman = 10 ms = 480 cerceve (48 kHz) */

typedef struct {
    uint32_t year;      /* tam yil (2026); irig_decode sadece son 2 haneyi dondurur */
    uint32_t doy;       /* yilin gunu 1..366 */
    uint32_t sod;       /* gun icindeki saniye 0..86399 */
} irig_time_t;

/* RTC (kernel_get_rtc_packed degeri) -> irig_time_t */
void irig_time_from_rtc(uint64_t packed, irig_time_t *t);
void irig_time_add_second(irig_time_t *t);

/* 100 elemanlik cerceveyi uretir / geri cozer (decode: 0 = tamam, <0 = hata). */
void irig_encode(const irig_time_t *t, uint8_t el[IRIG_ELEMENTS]);
int irig_decode(const uint8_t el[IRIG_ELEMENTS], irig_time_t *t);

/* Eleman tipi (IRIG_ZERO/ONE/MARK) icin 10 ms'lik stereo 16 bit PCM parcasi
 * (IRIG_SEG_FRAMES cerceve, L=R). Parcalar bir kez uretilir. */
const int16_t *irig_segment(int type);

/* Kendi kendine deneme: kodla -> geri coz -> karsilastir. 0 = hepsi dogru. */
int irig_selftest(void);

/* ---- AC97 uzerinden calma (arka plan gorevi) ---- */
#define IRIG_OK            0
#define IRIG_ERR_NO_AUDIO -1    /* AC97 hazir degil */
#define IRIG_ERR_BUSY     -2    /* baska bir ses isi suruyor */
#define IRIG_ERR_TASK     -3    /* gorev olusturulamadi */

/* RTC'deki saniye degisimini bekler, sonra 'seconds' cerceve calar. */
#define IRIG_FOREVER 0xFFFFFFFFu        /* irig_stop() denene kadar surer */
int irig_start(uint32_t seconds);
/* 1 kHz deneme sesi (ms), arka plan gorevi olarak. */
int audio_tone_start(uint32_t ms);
void irig_stop(void);
int audio_busy_now(void);
uint32_t irig_frames_sent(void);

/* ---- Genel ses isi (wav.c gibi modullerin kullanimi icin) ----
 * audio_job_start: 'entry' gorevini baslatir. Doner: IRIG_OK / IRIG_ERR_NO_AUDIO /
 * IRIG_ERR_BUSY / IRIG_ERR_TASK. Gorev isi bitince audio_job_end() cagirmali;
 * durdurma istegini (irig_stop(), 'irig stop') audio_stop_requested() ile gorur. */
int audio_job_start(const char *name, void (*entry)(void));
void audio_job_end(void);
int audio_stop_requested(void);
