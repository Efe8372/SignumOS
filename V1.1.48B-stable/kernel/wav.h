#pragma once
#include "types.h"
#include "fat16.h"

/* WAV (RIFF/WAVE, PCM) calici: AC97 uzerinden, arka plan gorevi olarak.
 *
 * Desteklenen bicim: tam sayi PCM, 8/16/24/32 bit, 1..8 kanal (ilk iki kanal
 * kullanilir; mono ise L = R), 1000..192000 Hz. AC97 cikisi sabit 48 kHz
 * oldugu icin diger hizlar dogrusal aradeger ile 48 kHz'e cevrilir.
 *
 * Dosya diskten akis olarak okunur: bellekte sadece 32 KB'lik kayan bir
 * pencere tutulur, bu yuzden dosya boyutu (WAV_MAX_BYTES siniri) RAM'e bagli
 * degildir. Sesi irig.c'deki "ses isi" mekanizmasi paylasir: ayni anda bir ses
 * isi (irig, ac97 tone, wav) calisabilir; 'irig stop' WAV'i da durdurur.
 * Calma sirasinda disk okuma hatasi olursa calma sessizce biter. */

#define WAV_OK               0
#define WAV_ERR_NO_AUDIO    -1   /* AC97 hazir degil */
#define WAV_ERR_BUSY        -2   /* baska bir ses isi suruyor */
#define WAV_ERR_READ        -3   /* dosya okunamadi */
#define WAV_ERR_NOMEM       -4   /* calma tamponu icin bellek alinamadi */
#define WAV_ERR_FORMAT      -5   /* gecerli bir WAV degil */
#define WAV_ERR_UNSUPPORTED -6   /* PCM degil / bit-kanal-hiz sinirlari disinda */
#define WAV_ERR_TOOBIG      -7   /* dosya WAV_MAX_BYTES'tan buyuk */
#define WAV_ERR_TASK        -8   /* calma gorevi olusturulamadi */

#define WAV_MAX_BYTES (100u * 1024u * 1024u)

typedef struct {
    uint32_t rate;          /* dosyadaki ornekleme hizi (Hz) */
    uint16_t channels;
    uint16_t bits;
    uint32_t frames;        /* dosyadaki cerceve sayisi (kanal basina ornek) */
} wav_info_t;

/* Dosyayi okur, dogrular ve calma gorevini baslatir; hemen doner.
 * Basarida WAV_OK doner ve *info doldurulur (info NULL olabilir). */
int wav_start(fat16_volume_t *vol, const fat16_dirent_t *entry, wav_info_t *info);

/* Calan WAV'i hemen durdurmasini ister (calmiyorsa bir sey yapmaz). */
void wav_stop(void);

/* 1 = WAV calma gorevi suruyor. */
int wav_playing(void);

const char *wav_strerror(int err);
