#pragma once
#include "types.h"
#include "ata.h"

#define FAT16_PARTITION_LBA 2048

#define FAT16_MAX_NAME 13


#define FAT_ATTR_READ_ONLY 0x01
#define FAT_ATTR_HIDDEN 0x02
#define FAT_ATTR_SYSTEM 0x04
#define FAT_ATTR_VOLUME_ID 0x08
#define FAT_ATTR_DIRECTORY 0x10
#define FAT_ATTR_ARCHIVE 0x20
#define FAT_ATTR_LFN 0x0F

typedef struct {
    char name[FAT16_MAX_NAME];
    uint8_t attr;
    uint32_t size;
    uint16_t first_cluster;
} fat16_dirent_t;

typedef struct {
    uint8_t drive;
    int mounted;

    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint8_t num_fats;
    uint16_t root_entry_count;
    uint16_t sectors_per_fat;

    uint32_t fat_start_lba;
    uint32_t root_start_lba;
    uint32_t root_sector_count;
    uint32_t data_start_lba;




    uint32_t total_sectors;
    uint32_t total_clusters;
} fat16_volume_t;

int fat16_init(uint8_t drive, fat16_volume_t *vol);

int fat16_list_root(fat16_volume_t *vol, fat16_dirent_t *out_entries, int max_entries);

int fat16_find_in_root(fat16_volume_t *vol, const char *name, fat16_dirent_t *out);

int fat16_read_file(fat16_volume_t *vol, const fat16_dirent_t *entry,
                     void *buffer, uint32_t buffer_cap);

/* Sirali (akis) okuma: dosyayi parca parca okur; buyuk dosyalar icin butun
 * dosya kadar bellek ayirmak gerekmez. Konum (kume/sektor) akis icinde
 * tutulur, her cagrida kume zinciri bastan gezilmez. */
typedef struct {
    fat16_volume_t *vol;
    uint16_t cluster;       /* su an okunan kume (0 / EOC: zincir bitti) */
    uint32_t sector;        /* kume icinde siradaki sektor */
    uint32_t remaining;     /* dosyada kalan bayt */
} fat16_stream_t;

int fat16_stream_open(fat16_volume_t *vol, const fat16_dirent_t *entry,
                      fat16_stream_t *st);

/* En cok 'cap' bayt okur ve okunan bayti dondurur (0 = dosya bitti, <0 = hata).
 * Dosyanin sonuna ulasilmiyorsa 'cap' sektor boyutunun (512) kati olmali;
 * degilse asagi yuvarlanir (cap < 512 ise hata). Okuma sektor sektor yapilir. */
int fat16_stream_read(fat16_stream_t *st, void *buffer, uint32_t cap);

int fat16_write_file(fat16_volume_t *vol, const char *filename,
                      const void *data, uint32_t size);

int fat16_delete_file(fat16_volume_t *vol, const char *filename);

/* Directory-aware API. dir_cluster == 0 means the root directory. */

int fat16_list_dir(fat16_volume_t *vol, uint16_t dir_cluster,
                    fat16_dirent_t *out_entries, int max_entries);

int fat16_find_in_dir(fat16_volume_t *vol, uint16_t dir_cluster,
                       const char *name, fat16_dirent_t *out);

int fat16_write_file_in_dir(fat16_volume_t *vol, uint16_t dir_cluster,
                             const char *filename, const void *data, uint32_t size);

int fat16_delete_file_in_dir(fat16_volume_t *vol, uint16_t dir_cluster,
                              const char *filename);

int fat16_mkdir(fat16_volume_t *vol, uint16_t parent_cluster, const char *dirname);

/* Walks a (possibly multi-segment, '/'-separated) path of subdirectories
 * starting at base_cluster. Empty path returns base_cluster unchanged. */
int fat16_resolve_dir(fat16_volume_t *vol, uint16_t base_cluster,
                       const char *path, uint16_t *out_cluster);

/* Diski (bolumu) bastan FAT16 olarak bicimlendirir (mkfs.fat benzeri):
 *   part_lba      : bolumun baslangic LBA'si (FAT16_PARTITION_LBA = 2048)
 *   total_sectors : bolum boyutu (sektor; 4096..65535, tipik 18432)
 *   label         : en cok 11 karakter (buyuk harfe cevrilir), NULL = "NO NAME"
 *   volume_id     : 32 bit seri no
 * Sadece boot sektoru + FAT'ler + kok dizin yazilir; veri alani silinmez.
 * 512 bayt sektor, kume basina 4 sektor, 2 FAT, 512 kok girdisi.
 * Doner: 0 = tamam, <0 = hata (boyut uygun degil / disk yazma hatasi). */
int fat16_format(uint8_t drive, uint32_t part_lba, uint32_t total_sectors,
                 const char *label, uint32_t volume_id);
