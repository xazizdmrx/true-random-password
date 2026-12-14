/*
 * entropi.c - Fiziksel entropi kaynakları, SHA-256 havuzu ve şifre üretimi
 *
 * Kaynaklar (hepsi tek bir SHA-256 havuzunda karıştırılır):
 *   1. RDSEED / RDRAND  : CPU içindeki donanım TRNG'si (termal gürültü)
 *   2. CPU jitter       : bellek erişimi sırasında ölçülen saat titreşimi
 *   3. Sıcaklık         : Windows "Thermal Zone" sensörleri (PDH)
 *   4. Fare hareketi    : kullanıcının pencere üzerindeki hareketleri
 *   5. Windows CSPRNG   : BCryptGenRandom (güvenlik ağı)
 *   6. Sistem durumu    : PID, TID, hassas zaman, bellek, ASLR adresleri
 *
 * Havuz bir hash fonksiyonu olduğu için zayıf bir kaynak sonucu
 * kötüleştiremez; sonuç en az en güçlü kaynak kadar güçlüdür.
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <bcrypt.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "entropi.h"

#if defined(_M_X64) || defined(__x86_64__) || defined(_M_IX86) || defined(__i386__)
#  define X86 1
#  include <immintrin.h>
#  if defined(_MSC_VER) && !defined(__clang__)
#    include <intrin.h>
#    define HEDEF(x)
#  else
#    include <cpuid.h>
#    include <x86intrin.h>
#    define HEDEF(x) __attribute__((target(x)))
#  endif
#else
#  define X86 0
#endif

#ifndef NT_SUCCESS
#  define NT_SUCCESS(s) (((NTSTATUS)(s)) >= 0)
#endif

const char *const SINIFLAR[4] = {
    "abcdefghijklmnopqrstuvwxyz",
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
    "0123456789",
    "!@#$%^&*()-_=+[]{};:,.<>?/",
};

/* ================================================================== */
/* Entropi havuzu: artımlı SHA-256                                     */
/* ================================================================== */

typedef struct {
    BCRYPT_ALG_HANDLE  alg;
    BCRYPT_HASH_HANDLE hash;
    uint64_t           toplam;
} Havuz;

static int havuz_ac(Havuz *h)
{
    memset(h, 0, sizeof *h);
    if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&h->alg, BCRYPT_SHA256_ALGORITHM, NULL, 0)))
        return 0;
    if (!NT_SUCCESS(BCryptCreateHash(h->alg, &h->hash, NULL, 0, NULL, 0, 0))) {
        BCryptCloseAlgorithmProvider(h->alg, 0);
        return 0;
    }
    return 1;
}

static void havuz_ekle(Havuz *h, const void *p, size_t n)
{
    BCryptHashData(h->hash, (PUCHAR)p, (ULONG)n, 0);
    h->toplam += n;
}

/* Her kaynağın verisini etiketle ayır (alan ayrımı). */
static void havuz_etiket(Havuz *h, const char *etiket)
{
    uint32_t n = (uint32_t)strlen(etiket);
    BCryptHashData(h->hash, (PUCHAR)&n, sizeof n, 0);
    BCryptHashData(h->hash, (PUCHAR)etiket, n, 0);
}

static void havuz_bitir(Havuz *h, uint8_t cikti[32])
{
    BCryptFinishHash(h->hash, cikti, 32, 0);
    BCryptDestroyHash(h->hash);
    BCryptCloseAlgorithmProvider(h->alg, 0);
}

/* ================================================================== */
/* Çıkış akışı: HMAC-SHA256(tohum, sayaç)                              */
/* ================================================================== */

typedef struct {
    BCRYPT_ALG_HANDLE alg;
    uint8_t  anahtar[32];
    uint64_t sayac;
    uint8_t  blok[32];
    int      kalan;
} Akis;

static int akis_ac(Akis *a, const uint8_t tohum[32])
{
    memset(a, 0, sizeof *a);
    memcpy(a->anahtar, tohum, 32);
    return NT_SUCCESS(BCryptOpenAlgorithmProvider(&a->alg, BCRYPT_SHA256_ALGORITHM,
                                                  NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG));
}

static uint8_t akis_bayt(Akis *a)
{
    if (a->kalan == 0) {
        BCRYPT_HASH_HANDLE hh;
        BCryptCreateHash(a->alg, &hh, NULL, 0, a->anahtar, 32, 0);
        BCryptHashData(hh, (PUCHAR)&a->sayac, sizeof a->sayac, 0);
        BCryptFinishHash(hh, a->blok, 32, 0);
        BCryptDestroyHash(hh);
        a->sayac++;
        a->kalan = 32;
    }
    return a->blok[32 - a->kalan--];
}

/* [0, n) aralığında, modulo sapması olmadan (reddetme örneklemesi). */
static unsigned akis_aralik(Akis *a, unsigned n)
{
    unsigned sinir = 256 - (256 % n);
    for (;;) {
        unsigned b = akis_bayt(a);
        if (b < sinir)
            return b % n;
    }
}

static void akis_kapat(Akis *a)
{
    SecureZeroMemory(a->anahtar, sizeof a->anahtar);
    SecureZeroMemory(a->blok, sizeof a->blok);
    BCryptCloseAlgorithmProvider(a->alg, 0);
}

/* ================================================================== */
/* Kaynaklar                                                           */
/* ================================================================== */

static uint64_t zaman_damgasi(void)
{
#if X86
    return __rdtsc();
#else
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)t.QuadPart;
#endif
}

/* ---- Kaynak 1: CPU donanım RNG (RDSEED tercih, yoksa RDRAND) ---- */

#if X86
static void cpuid_al(unsigned yaprak, unsigned alt, unsigned r[4])
{
#  if defined(_MSC_VER) && !defined(__clang__)
    int t[4];
    __cpuidex(t, (int)yaprak, (int)alt);
    for (int i = 0; i < 4; i++) r[i] = (unsigned)t[i];
#  else
    __cpuid_count(yaprak, alt, r[0], r[1], r[2], r[3]);
#  endif
}

HEDEF("rdseed") static int rdseed32(uint32_t *v)
{
    for (int i = 0; i < 256; i++) {
        unsigned int x;
        if (_rdseed32_step(&x)) { *v = x; return 1; }
        YieldProcessor();          /* TRNG geçici olarak boşalmış olabilir */
    }
    return 0;
}

HEDEF("rdrnd") static int rdrand32(uint32_t *v)
{
    for (int i = 0; i < 16; i++) {
        unsigned int x;
        if (_rdrand32_step(&x)) { *v = x; return 1; }
    }
    return 0;
}
#endif

static size_t kaynak_cpu_rng(Havuz *h, int *tur)
{
    *tur = RNG_YOK;
#if X86
    unsigned r[4];
    cpuid_al(0, 0, r);
    unsigned max_yaprak = r[0];
    int var_rdseed = 0, var_rdrand;
    if (max_yaprak >= 7) { cpuid_al(7, 0, r); var_rdseed = (r[1] >> 18) & 1; }
    cpuid_al(1, 0, r);
    var_rdrand = (r[2] >> 30) & 1;

    enum { ADET = 64 };            /* 64 x 32 bit = 256 bayt */
    uint32_t deger[ADET];
    size_t n = 0;
    if (var_rdseed) {
        *tur = RNG_RDSEED;
        while (n < ADET && rdseed32(&deger[n])) n++;
    } else if (var_rdrand) {
        *tur = RNG_RDRAND;
        while (n < ADET && rdrand32(&deger[n])) n++;
    }
    /* Bazı AMD işlemcilerdeki bilinen hata: hep 0xFFFFFFFF döndürme. */
    size_t bozuk = 0;
    for (size_t i = 0; i < n; i++)
        if (deger[i] == 0u || deger[i] == 0xFFFFFFFFu) bozuk++;
    if (n > 0 && bozuk * 2 > n) { *tur = RNG_BOZUK; n = 0; }

    if (n) {
        havuz_etiket(h, "cpu-rng");
        havuz_ekle(h, deger, n * sizeof deger[0]);
    }
    SecureZeroMemory(deger, sizeof deger);
    return n * sizeof deger[0];
#else
    (void)h;
    return 0;
#endif
}

/* ---- Kaynak 2: CPU zamanlama titreşimi (jitter) ----
 * Bellek/önbellek erişimlerinin süresi kesmeler, önbellek durumu,
 * frekans değişimi vb. yüzünden öngörülemez şekilde dalgalanır. */

static size_t kaynak_jitter(Havuz *h, double *bit_ornek, uint16_t ornek[JITTER_N])
{
    enum { BELLEK = 1 << 16 };
    static volatile uint8_t bellek[BELLEK];
    static uint16_t sayim[65536];

    uint64_t once = zaman_damgasi();
    for (int i = 0; i < JITTER_N; i++) {
        for (unsigned j = 0; j < 32; j++) {
            size_t k = ((size_t)i * 2654435761u + j * 4099u) & (BELLEK - 1);
            bellek[k] ^= (uint8_t)(once >> (j & 31));
        }
        uint64_t simdi = zaman_damgasi();
        ornek[i] = (uint16_t)(simdi - once);
        once = simdi;
    }

    /* Kaba min-entropi tahmini: -log2(en sık değerin olasılığı) */
    memset(sayim, 0, sizeof sayim);
    unsigned enbuyuk = 0;
    for (int i = 0; i < JITTER_N; i++)
        if (++sayim[ornek[i]] > enbuyuk) enbuyuk = sayim[ornek[i]];
    *bit_ornek = -log2((double)enbuyuk / JITTER_N);

    havuz_etiket(h, "jitter");
    havuz_ekle(h, ornek, JITTER_N * sizeof ornek[0]);
    return JITTER_N * sizeof ornek[0];
}

/* ---- Kaynak 3: Sıcaklık sensörleri (PDH "Thermal Zone Information") ---- */

typedef struct {
    int      bolge, okuma, degisti;
    double   ort_c;
    size_t   bayt;
    LONGLONG ilk_ham;
} Sicaklik;

static void kaynak_sicaklik(Havuz *h, Sicaklik *s)
{
    static const struct { const wchar_t *yol; double bolen; } sayaclar[] = {
        { L"\\Thermal Zone Information(*)\\High Precision Temperature", 10.0 }, /* 0.1 K */
        { L"\\Thermal Zone Information(*)\\Temperature",                 1.0 }, /* K */
    };

    for (size_t k = 0; k < sizeof sayaclar / sizeof sayaclar[0]; k++) {
        PDH_HQUERY sorgu;
        PDH_HCOUNTER sayac;
        if (PdhOpenQueryW(NULL, 0, &sorgu) != ERROR_SUCCESS)
            continue;
        if (PdhAddEnglishCounterW(sorgu, sayaclar[k].yol, 0, &sayac) != ERROR_SUCCESS ||
            PdhCollectQueryData(sorgu) != ERROR_SUCCESS) {
            PdhCloseQuery(sorgu);
            continue;
        }
        DWORD boyut = 0, adet = 0;
        if (PdhGetRawCounterArrayW(sayac, &boyut, &adet, NULL) != (PDH_STATUS)PDH_MORE_DATA) {
            PdhCloseQuery(sorgu);
            continue;
        }
        PDH_RAW_COUNTER_ITEM_W *dizi = malloc(boyut);
        if (dizi && PdhGetRawCounterArrayW(sayac, &boyut, &adet, dizi) == ERROR_SUCCESS && adet > 0) {
            havuz_etiket(h, "sicaklik");
            double toplam = 0;
            int gecerli = 0;
            for (DWORD i = 0; i < adet; i++) {
                PDH_RAW_COUNTER *rc = &dizi[i].RawValue;
                havuz_ekle(h, &rc->FirstValue, sizeof rc->FirstValue);
                havuz_ekle(h, &rc->TimeStamp, sizeof rc->TimeStamp);
                s->bayt += sizeof rc->FirstValue + sizeof rc->TimeStamp;
                if (i == 0) {
                    if (s->okuma == 0) s->ilk_ham = rc->FirstValue;
                    else if (rc->FirstValue != s->ilk_ham) s->degisti = 1;
                }
                double c = (double)rc->FirstValue / sayaclar[k].bolen - 273.15;
                if (c > -40.0 && c < 150.0) { toplam += c; gecerli++; }
            }
            s->okuma++;
            if (gecerli) {
                s->bolge = gecerli;
                s->ort_c = toplam / gecerli;
            }
            free(dizi);
            PdhCloseQuery(sorgu);
            return;
        }
        free(dizi);
        PdhCloseQuery(sorgu);
    }
}

/* ---- Kaynak 5 ve 6: Windows CSPRNG ve sistem durumu ---- */

static size_t kaynak_isletim_sistemi(Havuz *h)
{
    uint8_t tampon[64];
    if (!NT_SUCCESS(BCryptGenRandom(NULL, tampon, sizeof tampon, BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
        return 0;
    havuz_etiket(h, "bcrypt");
    havuz_ekle(h, tampon, sizeof tampon);
    SecureZeroMemory(tampon, sizeof tampon);
    return sizeof tampon;
}

static size_t kaynak_sistem(Havuz *h)
{
    struct {
        DWORD pid, tid;
        LARGE_INTEGER qpc;
        FILETIME ft;
        ULONGLONG tick;
        MEMORYSTATUSEX bellek;
        POINT imlec;
        uintptr_t yigin, yigin_bellek, kod;
        FILETIME olusma, cikis, cekirdek, kullanici;
    } d;
    memset(&d, 0, sizeof d);
    d.pid = GetCurrentProcessId();
    d.tid = GetCurrentThreadId();
    QueryPerformanceCounter(&d.qpc);
    GetSystemTimePreciseAsFileTime(&d.ft);
    d.tick = GetTickCount64();
    d.bellek.dwLength = sizeof d.bellek;
    GlobalMemoryStatusEx(&d.bellek);
    GetCursorPos(&d.imlec);
    void *p = malloc(16);
    d.yigin = (uintptr_t)&d;            /* ASLR: adresler her çalıştırmada farklı */
    d.yigin_bellek = (uintptr_t)p;
    d.kod = (uintptr_t)&kaynak_sistem;
    free(p);
    GetProcessTimes(GetCurrentProcess(), &d.olusma, &d.cikis, &d.cekirdek, &d.kullanici);

    havuz_etiket(h, "sistem");
    havuz_ekle(h, &d, sizeof d);
    return sizeof d;
}

/* ================================================================== */
/* Şifre üretimi                                                        */
/* ================================================================== */

static void sifre_uret(Akis *a, const char *alfabe, const char *const *siniflar, int k,
                       int uzunluk, char *cikti)
{
    unsigned n = (unsigned)strlen(alfabe);
    int zorunlu = uzunluk >= k;          /* her sınıftan en az bir karakter */

    for (int deneme = 0; deneme < 10000; deneme++) {
        for (int i = 0; i < uzunluk; i++)
            cikti[i] = alfabe[akis_aralik(a, n)];
        cikti[uzunluk] = '\0';
        if (!zorunlu)
            return;
        int tamam = 1;
        for (int s = 0; s < k && tamam; s++)
            if (strpbrk(cikti, siniflar[s]) == NULL) tamam = 0;
        if (tamam)
            return;
    }
}

int entropi_uret(Uretim *u)
{
    if (u->uzunluk < SIFRE_MIN) u->uzunluk = SIFRE_MIN;
    if (u->uzunluk > SIFRE_MAKS) u->uzunluk = SIFRE_MAKS;

    Havuz h;
    if (!havuz_ac(&h))
        return 0;

    Sicaklik s;
    memset(&s, 0, sizeof s);

    kaynak_sicaklik(&h, &s);                                    /* ilk okuma */
    u->b_rng = kaynak_cpu_rng(&h, &u->rng_tur);
    u->b_jitter = kaynak_jitter(&h, &u->jitter_bit, u->gurultu);
    kaynak_sicaklik(&h, &s);                                    /* yük altında */
    u->b_jitter += kaynak_jitter(&h, &u->jitter_bit, u->gurultu);

    u->b_fare = 0;
    if (u->fare && u->fare_n > 0) {
        havuz_etiket(&h, "fare");
        u->b_fare = (size_t)u->fare_n * sizeof *u->fare;
        havuz_ekle(&h, u->fare, u->b_fare);
    }
    u->b_os = kaynak_isletim_sistemi(&h);
    u->b_sistem = kaynak_sistem(&h);
    kaynak_sicaklik(&h, &s);                                    /* son okuma */

    u->sic_bolge = s.bolge;
    u->sic_okuma = s.okuma;
    u->sic_degisti = s.degisti;
    u->sic_c = s.ort_c;
    u->b_sicaklik = s.bayt;
    u->toplam = h.toplam;

    uint8_t tohum[32];
    havuz_bitir(&h, tohum);

    Akis a;
    int ok = akis_ac(&a, tohum);
    SecureZeroMemory(tohum, sizeof tohum);
    if (!ok)
        return 0;

    const char *siniflar[4];
    int k = 0;
    u->alfabe[0] = '\0';
    for (int i = 0; i < 4; i++)
        if (u->sinif[i]) {
            siniflar[k++] = SINIFLAR[i];
            strcat(u->alfabe, SINIFLAR[i]);
        }
    if (k == 0) {                       /* hiçbiri seçilmediyse küçük harf */
        siniflar[k++] = SINIFLAR[0];
        strcpy(u->alfabe, SINIFLAR[0]);
    }

    for (int i = 0; i < SIFRE_ADET; i++)
        sifre_uret(&a, u->alfabe, siniflar, k, u->uzunluk, u->sifre[i]);
    akis_kapat(&a);

    u->bit = u->uzunluk * log2((double)strlen(u->alfabe));
    return 1;
}
