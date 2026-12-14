/*
 * entropi.h - Fiziksel entropi kaynaklarından şifre üretimi (çekirdek)
 */
#ifndef ENTROPI_H
#define ENTROPI_H

#include <stddef.h>
#include <stdint.h>

#define SIFRE_ADET  5
#define SIFRE_MIN   8
#define SIFRE_MAKS  64
#define JITTER_N    4096
#define FARE_MAKS   1024

/* RDSEED/RDRAND durumu */
enum { RNG_YOK = 0, RNG_RDSEED, RNG_RDRAND, RNG_BOZUK };

/* Pencere üzerindeki tek bir fare hareketi kaydı. */
typedef struct {
    int32_t  x, y;
    uint64_t zaman;
} FareKayit;

typedef struct {
    /* --- girdiler --- */
    int              uzunluk;     /* SIFRE_MIN..SIFRE_MAKS */
    int              sinif[4];    /* küçük, büyük, rakam, sembol açık mı */
    const FareKayit *fare;        /* toplanan fare hareketleri (NULL olabilir) */
    int              fare_n;

    /* --- çıktılar --- */
    char     sifre[SIFRE_ADET][SIFRE_MAKS + 1];
    char     alfabe[100];
    double   bit;                 /* şifre başına entropi */

    int      rng_tur;
    size_t   b_rng, b_jitter, b_sicaklik, b_fare, b_os, b_sistem;
    uint64_t toplam;              /* havuza giren toplam bayt */

    double   jitter_bit;          /* örnek başına kaba min-entropi */
    uint16_t gurultu[JITTER_N];   /* görselleştirme için jitter örnekleri */

    int      sic_bolge;           /* okunan sensör sayısı (0 = yok) */
    int      sic_okuma;
    int      sic_degisti;         /* okumalar arasında değer değişti mi */
    double   sic_c;
} Uretim;

extern const char *const SINIFLAR[4];

/* Tüm kaynakları toplar, karıştırır ve SIFRE_ADET şifre üretir. */
int entropi_uret(Uretim *u);

#endif
