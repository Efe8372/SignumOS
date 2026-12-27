#pragma once
#include "types.h"

/* Intel ICH uyumlu AC'97 surucusu (QEMU'nun "AC97" aygiti).
 * Cikis bicimi sabit: 48000 Hz, 16 bit, stereo (L,R ardisik), isaretli.
 * Cagri sirasi: pit ve zamanlayici (sched) calisirken ac97_init(); sonra
 * ac97_write()/ac97_drain(). Hepsi yoklama (polling) ile, kesme yok. */

#define AC97_RATE 48000

#define AC97_OK            0
#define AC97_ERR_NO_DEVICE -1   /* PCI'da ses denetleyicisi yok */
#define AC97_ERR_BAR       -2   /* BAR'lar I/O portu degil */
#define AC97_ERR_CODEC     -3   /* kodek hazir olmadi */
#define AC97_ERR_NOMEM     -4   /* DMA belleği alinamadi */
#define AC97_ERR_RESET     -5   /* PCM cikis kutusu resetlenemedi */

int ac97_init(void);
int ac97_ready(void);
const char *ac97_strerror(int err);

/* 0..31 (31 = en yuksek). */
void ac97_set_volume(uint8_t level);

/* Stereo ornekleri kuyruga yazar: frames = (L,R) cifti sayisi.
 * Halka doluysa task_yield() ile bekler. */
void ac97_write(const int16_t *pcm, uint32_t frames);

/* Kalan kismi sessizlikle tamamlar ve butun veri calip bitene kadar bekler. */
void ac97_drain(void);

/* Calmayi HEMEN keser, kuyruktaki (henuz calinmamis) veriyi atar. */
void ac97_stop(void);

/* Deneme: 1 kHz sinus, yaklasik ms milisaniye (10 ms'nin kati). */
void ac97_test_tone(uint32_t ms);
