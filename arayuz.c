/*
 * arayuz.c - Gerçek Rastgele Şifre: Win32 grafik arayüzü
 *
 * Tüm kontroller GDI ile elle çizilir (koyu tema, DPI duyarlı).
 * Pencere üzerindeki fare hareketleri sürekli toplanıp bir sonraki
 * üretimde entropi havuzuna eklenir.
 */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#ifndef UNICODE
#  define UNICODE
#endif
#ifndef _UNICODE
#  define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <wchar.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "entropi.h"

/* ================================================================== */
/* Sabitler                                                            */
/* ================================================================== */

#define PENCERE_W 880
#define PENCERE_H 508
#define STIL (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX)

/* Renkler */
#define C_ARKA    RGB(16, 17, 24)
#define C_KART    RGB(25, 27, 37)
#define C_KART2   RGB(36, 39, 54)
#define C_KENAR   RGB(44, 48, 64)
#define C_YAZI    RGB(232, 234, 242)
#define C_SOLUK   RGB(140, 145, 165)
#define C_SOLUK2  RGB(92, 97, 118)
#define C_CAM     RGB(34, 211, 238)
#define C_MOR     RGB(168, 85, 247)
#define C_PEMBE   RGB(236, 72, 153)
#define C_YESIL   RGB(74, 222, 128)
#define C_SARI    RGB(251, 191, 36)
#define C_KIRMIZI RGB(248, 113, 113)
#define C_LIME    RGB(163, 230, 53)

static const COLORREF SINIF_RENK[4] = {
    RGB(229, 231, 235), RGB(103, 232, 249), RGB(252, 211, 77), RGB(244, 114, 182)
};
static const wchar_t *const SINIF_ORNEK[4] = { L"abc", L"ABC", L"123", L"#$%" };
static const wchar_t *const SINIF_AD[4]    = { L"Küçük", L"Büyük", L"Rakam", L"Sembol" };

/* Yerleşim (96 DPI mantıksal piksel) */
enum {
    SOL_X = 24, SOL_Y = 80, SOL_W = 380, SOL_H = 404,
    KAYNAK_Y = 124, KAYNAK_ADIM = 42,
    SERIT_X = 40, SERIT_Y = 404, SERIT_W = 348, SERIT_H = 40, PIKSEL = 4,
    SAG_X = 424, SAG_W = 432,
    SURGU_Y = 112,
    ANAHTAR_Y = 136, ANAHTAR_W = 102, ANAHTAR_H = 34,
    GUC_Y = 188,
    LISTE_Y = 214, LISTE_H = 206, SATIR_H = 38,
    BUTON_Y = 432, BUTON_H = 44,
    DURUM_Y = 484
};

/* Tıklanabilir bölgeler */
enum { H_YOK = -1, H_SURGU = 100, H_ANAHTAR = 200, H_SATIR = 300, H_BUTON = 400 };

/* Zamanlayıcılar */
enum { T_ANIM = 1, T_PARLA = 2, T_PANO = 3 };

#define PANO_SURE   30     /* saniye sonra pano temizlenir */
#define FARE_HEDEF  256    /* %100 için gereken hareket sayısı */

/* ================================================================== */
/* Durum                                                               */
/* ================================================================== */

static HINSTANCE uyg;
static HWND      pencere;
static int       dpi = 96;
static HDC       dc;                 /* o an çizilen (bellek) DC */
static HICON     ikon_baslik;

static HFONT f_baslik, f_alt, f_normal, f_kalin, f_kucuk, f_bolum, f_deger, f_buton, f_mono;
static wchar_t yazi_tipi[LF_FACESIZE] = L"Segoe UI";
static wchar_t mono_tipi[LF_FACESIZE] = L"Consolas";

static Uretim    U;
static FareKayit fare[FARE_MAKS];
static int       fare_n;

static int ayar_uzunluk = 20;
static int ayar_sinif[4] = { 1, 1, 1, 1 };

static int   hover = H_YOK, basili = H_YOK, surukle = 0, fare_izleniyor = 0;
static int   animasyon = 0;
static DWORD anim_bas;
static int   kopyalanan = -1;
static int   pano_kalan = 0, pano_no = 0;
static DWORD pano_sira = 0;

static COLORREF gurultu_palet[24];

/* Süsleme amaçlı hızlı rastgele (yalnızca animasyon; şifrede kullanılmaz). */
static uint64_t sus_durum = 0x9E3779B97F4A7C15ull;
static uint32_t sus(void)
{
    sus_durum ^= sus_durum << 13;
    sus_durum ^= sus_durum >> 7;
    sus_durum ^= sus_durum << 17;
    return (uint32_t)(sus_durum >> 32);
}

/* ================================================================== */
/* Çizim yardımcıları                                                   */
/* ================================================================== */

static int S(int v) { return MulDiv(v, dpi, 96); }

static RECT R(int x, int y, int w, int h)
{
    RECT r = { S(x), S(y), S(x + w), S(y + h) };
    return r;
}

static COLORREF karis(COLORREF a, COLORREF b, double t)
{
    return RGB((int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t),
               (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
               (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}

static COLORREF uc_renk(COLORREF a, COLORREF b, COLORREF c, double t)
{
    return t < 0.5 ? karis(a, b, t * 2) : karis(b, c, (t - 0.5) * 2);
}

static void dolgu(RECT r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void yuvarlak(RECT r, int yaricap, COLORREF ic, COLORREF kenar)
{
    HBRUSH b = CreateSolidBrush(ic);
    HPEN p = CreatePen(PS_SOLID, 1, kenar);
    HGDIOBJ eb = SelectObject(dc, b), ep = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(yaricap) * 2, S(yaricap) * 2);
    SelectObject(dc, eb);
    SelectObject(dc, ep);
    DeleteObject(b);
    DeleteObject(p);
}

static void daire(int cx, int cy, int r, COLORREF ic, COLORREF kenar, int kalinlik)
{
    HBRUSH b = CreateSolidBrush(ic);
    HPEN p = CreatePen(PS_SOLID, kalinlik, kenar);
    HGDIOBJ eb = SelectObject(dc, b), ep = SelectObject(dc, p);
    Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectObject(dc, eb);
    SelectObject(dc, ep);
    DeleteObject(b);
    DeleteObject(p);
}

static void gecis(RECT r, COLORREF a, COLORREF b)
{
    TRIVERTEX v[2] = {
        { r.left,  r.top,    (COLOR16)(GetRValue(a) << 8), (COLOR16)(GetGValue(a) << 8),
                             (COLOR16)(GetBValue(a) << 8), 0xFF00 },
        { r.right, r.bottom, (COLOR16)(GetRValue(b) << 8), (COLOR16)(GetGValue(b) << 8),
                             (COLOR16)(GetBValue(b) << 8), 0xFF00 },
    };
    GRADIENT_RECT g = { 0, 1 };
    GradientFill(dc, v, 2, &g, 1, GRADIENT_FILL_RECT_H);
}

/* Üç duraklı yatay geçişle doldurulmuş yuvarlak dikdörtgen. */
static void gecis_yuvarlak(RECT r, int yaricap, COLORREF a, COLORREF b, COLORREF c)
{
    if (r.right - r.left < 2) return;
    HRGN rg = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1,
                                 S(yaricap) * 2, S(yaricap) * 2);
    SelectClipRgn(dc, rg);
    int orta = (r.left + r.right) / 2;
    RECT r1 = r, r2 = r;
    r1.right = orta;
    r2.left = orta;
    gecis(r1, a, b);
    gecis(r2, b, c);
    SelectClipRgn(dc, NULL);
    DeleteObject(rg);
}

static void yazi(HFONT f, COLORREF c, int x, int y, const wchar_t *s)
{
    SelectObject(dc, f);
    SetTextColor(dc, c);
    TextOutW(dc, S(x), S(y), s, (int)wcslen(s));
}

static void yazi_kutu(HFONT f, COLORREF c, RECT r, UINT bicim, const wchar_t *s)
{
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, bicim | DT_NOPREFIX);
}

static int yazi_genislik(HFONT f, const wchar_t *s)
{
    SIZE sz;
    SelectObject(dc, f);
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    return sz.cx;
}

/* Fiziksel x'ten başlayarak yazar, yeni x'i döndürür. */
static int yazi_parca(HFONT f, COLORREF c, int px, int py, const wchar_t *s)
{
    SelectObject(dc, f);
    SetTextColor(dc, c);
    TextOutW(dc, px, py, s, (int)wcslen(s));
    return px + yazi_genislik(f, s);
}

static void gecisli_yazi(HFONT f, int x, int y, const wchar_t *s)
{
    int n = (int)wcslen(s), px = S(x);
    SelectObject(dc, f);
    for (int i = 0; i < n; i++) {
        SIZE sz;
        SetTextColor(dc, uc_renk(C_CAM, C_MOR, C_PEMBE, n > 1 ? (double)i / (n - 1) : 0));
        TextOutW(dc, px, S(y), &s[i], 1);
        GetTextExtentPoint32W(dc, &s[i], 1, &sz);
        px += sz.cx;
    }
}

static void bolum_basligi(int x, int y, const wchar_t *s)
{
    SetTextCharacterExtra(dc, S(1));
    yazi(f_bolum, C_SOLUK2, x, y, s);
    SetTextCharacterExtra(dc, 0);
}

static void binlik(uint64_t v, wchar_t *buf)
{
    wchar_t tmp[32];
    int n = swprintf(tmp, 32, L"%llu", (unsigned long long)v), j = 0;
    for (int i = 0; i < n; i++) {
        if (i && (n - i) % 3 == 0) buf[j++] = L'.';
        buf[j++] = tmp[i];
    }
    buf[j] = 0;
}

static COLORREF karakter_rengi(char c)
{
    if (c >= 'a' && c <= 'z') return SINIF_RENK[0];
    if (c >= 'A' && c <= 'Z') return SINIF_RENK[1];
    if (c >= '0' && c <= '9') return SINIF_RENK[2];
    return SINIF_RENK[3];
}

/* ================================================================== */
/* Yazı tipleri                                                         */
/* ================================================================== */

static int CALLBACK font_bulundu(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD t, LPARAM lp)
{
    (void)lf; (void)tm; (void)t;
    *(int *)lp = 1;
    return 0;
}

static int font_var(const wchar_t *ad)
{
    LOGFONTW lf;
    memset(&lf, 0, sizeof lf);
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, ad, LF_FACESIZE - 1);
    int var = 0;
    HDC h = GetDC(NULL);
    EnumFontFamiliesExW(h, &lf, font_bulundu, (LPARAM)&var, 0);
    ReleaseDC(NULL, h);
    return var;
}

static HFONT font_yap(int px, int agirlik, const wchar_t *ad)
{
    return CreateFontW(-S(px), 0, 0, 0, agirlik, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, ad);
}

static void sil(HFONT *f)
{
    if (*f) { DeleteObject(*f); *f = NULL; }
}

/* Şifre yazı tipini, en uzun şifre satıra sığacak boyutta seç. */
static void mono_ayarla(void)
{
    int sigan = S(SAG_W - 16 - 44 - 14);
    HDC h = GetDC(pencere);
    HGDIOBJ eski = SelectObject(h, GetStockObject(SYSTEM_FONT));
    sil(&f_mono);
    for (int px = 18; px >= 8; px--) {
        HFONT f = font_yap(px, FW_NORMAL, mono_tipi);
        SIZE sz;
        SelectObject(h, f);
        GetTextExtentPoint32W(h, L"W", 1, &sz);
        SelectObject(h, GetStockObject(SYSTEM_FONT));
        if (sz.cx * ayar_uzunluk <= sigan || px == 8) { f_mono = f; break; }
        DeleteObject(f);
    }
    SelectObject(h, eski);
    ReleaseDC(pencere, h);
}

static void fontlari_yap(void)
{
    sil(&f_baslik); sil(&f_alt); sil(&f_normal); sil(&f_kalin);
    sil(&f_kucuk); sil(&f_bolum); sil(&f_deger); sil(&f_buton);
    f_baslik = font_yap(25, FW_SEMIBOLD, yazi_tipi);
    f_alt    = font_yap(13, FW_NORMAL,   yazi_tipi);
    f_normal = font_yap(14, FW_NORMAL,   yazi_tipi);
    f_kalin  = font_yap(14, FW_SEMIBOLD, yazi_tipi);
    f_kucuk  = font_yap(12, FW_NORMAL,   yazi_tipi);
    f_bolum  = font_yap(11, FW_BOLD,     yazi_tipi);
    f_deger  = font_yap(24, FW_SEMIBOLD, yazi_tipi);
    f_buton  = font_yap(15, FW_SEMIBOLD, yazi_tipi);
    mono_ayarla();
}

static void ikon_yukle(void)
{
    if (ikon_baslik) DestroyIcon(ikon_baslik);
    ikon_baslik = (HICON)LoadImageW(uyg, MAKEINTRESOURCEW(1), IMAGE_ICON, S(44), S(44), 0);
}

/* ================================================================== */
/* Bölümlerin çizimi                                                    */
/* ================================================================== */

static void ciz_baslik(void)
{
    if (ikon_baslik)
        DrawIconEx(dc, S(24), S(16), ikon_baslik, S(44), S(44), 0, NULL, DI_NORMAL);
    gecisli_yazi(f_baslik, 80, 14, L"Gerçek Rastgele Şifre");
    yazi(f_alt, C_SOLUK, 81, 46, L"Fiziksel gürültüden kriptografik şifre üretici");
}

/* Bir entropi kaynağı satırı: durum noktası, ad, açıklama, bayt sayısı. */
static void kaynak_satiri(int y, COLORREF nokta, const wchar_t *ad, const wchar_t *alt,
                          size_t bayt, int cubuklu)
{
    int x = SOL_X;
    daire(S(x + 20), S(y + 10), S(4), nokta, nokta, 1);
    yazi(f_normal, C_YAZI, x + 32, y + 1, ad);
    yazi_kutu(f_kucuk, C_SOLUK, R(x + 32, y + 21, cubuklu ? 250 : 330, 16),
              DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, alt);

    wchar_t b[32] = L"—";
    if (bayt) {
        binlik(bayt, b);
        wcscat(b, L" B");
    }
    yazi_kutu(f_kucuk, bayt ? C_CAM : C_SOLUK2, R(x + 244, y + 3, 120, 16),
              DT_RIGHT | DT_SINGLELINE, b);
}

static void kucuk_cubuk(int y, double oran, COLORREF a, COLORREF b)
{
    int x = SOL_X + SOL_W - 16 - 70;
    if (oran < 0) oran = 0;
    if (oran > 1) oran = 1;
    yuvarlak(R(x, y, 70, 5), 2, C_KART2, C_KART2);
    if (oran > 0.03)
        gecis_yuvarlak(R(x, y, (int)(70 * oran), 5), 2, a, karis(a, b, 0.5), b);
}

static void ciz_serit(void)
{
    enum { SUT = SERIT_W / PIKSEL, SAT = SERIT_H / PIKSEL, KARE = SUT * SAT };
    static uint32_t piks[KARE];
    int kareler = JITTER_N / KARE, kare = kareler - 1;
    if (animasyon) {
        int k = (int)(GetTickCount() - anim_bas) / 90;
        if (k < kare) kare = k;
    }
    const uint16_t *p = U.gurultu + (size_t)kare * KARE;
    for (int i = 0; i < KARE; i++) {
        COLORREF c = gurultu_palet[p[i] % 24];
        piks[i] = ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c);
    }

    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = SUT;
    bi.bmiHeader.biHeight = -SAT;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    RECT r = R(SERIT_X, SERIT_Y, SERIT_W, SERIT_H);
    HRGN rg = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, S(12), S(12));
    SelectClipRgn(dc, rg);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, SUT, SAT,
                  piks, &bi, DIB_RGB_COLORS, SRCCOPY);
    SelectClipRgn(dc, NULL);
    DeleteObject(rg);
}

static void ciz_kaynaklar(void)
{
    wchar_t alt[96];
    int y = KAYNAK_Y;

    yuvarlak(R(SOL_X, SOL_Y, SOL_W, SOL_H), 12, C_KART, C_KENAR);
    bolum_basligi(SOL_X + 16, SOL_Y + 16, L"ENTROPİ KAYNAKLARI");

    /* 1. CPU donanım RNG */
    const wchar_t *rng =
        U.rng_tur == RNG_RDSEED ? L"RDSEED · çip içi termal gürültü" :
        U.rng_tur == RNG_RDRAND ? L"RDRAND · çip içi termal gürültü" :
        U.rng_tur == RNG_BOZUK  ? L"Bozuk çıktı verdi, yok sayıldı" :
                                  L"Bu işlemcide yok";
    kaynak_satiri(y, U.b_rng ? C_YESIL : C_KIRMIZI, L"CPU donanım RNG", rng, U.b_rng, 0);
    y += KAYNAK_ADIM;

    /* 2. Jitter */
    swprintf(alt, 96, L"Zamanlama titreşimi · ~%.1f bit/örnek", U.jitter_bit);
    kaynak_satiri(y, C_YESIL, L"CPU titreşimi", alt, U.b_jitter, 0);
    y += KAYNAK_ADIM;

    /* 3. Sıcaklık */
    if (U.sic_bolge) {
        swprintf(alt, 96, L"%.1f °C · %ls", U.sic_c,
                 U.sic_degisti ? L"değer değişiyor" : L"değer sabit, katkısı düşük");
        kaynak_satiri(y, U.sic_degisti ? C_YESIL : C_SARI, L"Sıcaklık sensörü", alt,
                      U.b_sicaklik, 1);
        COLORREF c = U.sic_c < 45 ? C_YESIL : U.sic_c < 70 ? C_SARI : C_KIRMIZI;
        kucuk_cubuk(y + 26, U.sic_c / 100.0, karis(c, C_KART, 0.5), c);
    } else {
        kaynak_satiri(y, C_SOLUK2, L"Sıcaklık sensörü", L"Sensör okunamadı", 0, 0);
    }
    y += KAYNAK_ADIM;

    /* 4. Fare */
    kaynak_satiri(y, U.b_fare ? C_YESIL : C_SOLUK2, L"Fare hareketi",
                  fare_n >= FARE_HEDEF ? L"Yeterli hareket toplandı"
                                       : L"Pencerede fareyi gezdir",
                  U.b_fare, 1);
    kucuk_cubuk(y + 26, (double)fare_n / FARE_HEDEF, C_CAM, C_MOR);
    y += KAYNAK_ADIM;

    /* 5. Windows CSPRNG */
    kaynak_satiri(y, U.b_os ? C_YESIL : C_KIRMIZI, L"Windows CSPRNG",
                  L"BCryptGenRandom · güvenlik ağı", U.b_os, 0);
    y += KAYNAK_ADIM;

    /* 6. Sistem durumu */
    kaynak_satiri(y, C_YESIL, L"Sistem durumu", L"PID, hassas zaman, bellek, ASLR",
                  U.b_sistem, 0);

    /* Canlı gürültü şeridi */
    bolum_basligi(SERIT_X, SERIT_Y - 18, L"CANLI GÜRÜLTÜ · CPU TİTREŞİM ÖRNEKLERİ");
    ciz_serit();

    /* Karıştırma hattı */
    wchar_t b[48];
    binlik(U.toplam, b);
    wcscat(b, L" bayt");
    int px = S(SOL_X + 16), py = S(SOL_Y + SOL_H - 30);
    px = yazi_parca(f_kalin, C_CAM, px, py, b);
    px = yazi_parca(f_normal, C_SOLUK2, px, py, L"   →   ");
    px = yazi_parca(f_kalin, C_YAZI, px, py, L"SHA-256");
    px = yazi_parca(f_normal, C_SOLUK2, px, py, L"   →   ");
    yazi_parca(f_kalin, C_YESIL, px, py, L"256 bit tohum");
}

static double ayar_bit(void)
{
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (ayar_sinif[i]) n += (int)strlen(SINIFLAR[i]);
    return n > 1 ? ayar_uzunluk * log2((double)n) : 0;
}

static int surgu_x(void)
{
    return SAG_X + (ayar_uzunluk - SIFRE_MIN) * SAG_W / (SIFRE_MAKS - SIFRE_MIN);
}

static void ciz_ayarlar(void)
{
    wchar_t t[64];

    /* Uzunluk kaydırıcısı */
    yazi(f_normal, C_SOLUK, SAG_X, 84, L"Uzunluk");
    swprintf(t, 64, L"%d", ayar_uzunluk);
    yazi_kutu(f_deger, C_YAZI, R(SAG_X + SAG_W - 160, 70, 160, 34), DT_RIGHT | DT_SINGLELINE, t);

    int kx = surgu_x();
    yuvarlak(R(SAG_X, SURGU_Y, SAG_W, 6), 3, C_KART2, C_KART2);
    gecis_yuvarlak(R(SAG_X, SURGU_Y, kx - SAG_X, 6), 3, C_CAM,
                   uc_renk(C_CAM, C_MOR, C_PEMBE, 0.25 * (kx - SAG_X) / SAG_W),
                   uc_renk(C_CAM, C_MOR, C_PEMBE, (double)(kx - SAG_X) / SAG_W));
    int etkin = surukle || hover == H_SURGU;
    if (etkin)
        daire(S(kx), S(SURGU_Y + 3), S(15), RGB(48, 38, 78), RGB(48, 38, 78), 1);
    daire(S(kx), S(SURGU_Y + 3), S(etkin ? 10 : 9), RGB(255, 255, 255), C_MOR, S(2));

    /* Karakter sınıfı anahtarları */
    for (int i = 0; i < 4; i++) {
        int ax = SAG_X + i * (ANAHTAR_W + 10);
        RECT r = R(ax, ANAHTAR_Y, ANAHTAR_W, ANAHTAR_H);
        int acik = ayar_sinif[i], v = hover == H_ANAHTAR + i;
        COLORREF ic = acik ? RGB(34, 38, 56) : C_ARKA;
        COLORREF ke = acik ? karis(SINIF_RENK[i], C_KART, v ? 0.1 : 0.45) : (v ? C_SOLUK2 : C_KENAR);
        yuvarlak(r, 8, ic, ke);

        wchar_t ad[16];
        swprintf(ad, 16, L"  %ls", SINIF_AD[i]);
        int w1 = yazi_genislik(f_kalin, SINIF_ORNEK[i]), w2 = yazi_genislik(f_kucuk, ad);
        int px = (r.left + r.right) / 2 - (w1 + w2) / 2;
        RECT t1 = r, t2 = r;
        t1.left = px;
        t2.left = px + w1;
        yazi_kutu(f_kalin, acik ? SINIF_RENK[i] : C_SOLUK2, t1, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                  SINIF_ORNEK[i]);
        yazi_kutu(f_kucuk, acik ? C_YAZI : C_SOLUK2, t2, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ad);
    }

    /* Güç göstergesi */
    double bit = ayar_bit();
    COLORREF c;
    const wchar_t *et;
    if (bit < 50)       { c = C_KIRMIZI; et = L"zayıf"; }
    else if (bit < 80)  { c = C_SARI;    et = L"orta"; }
    else if (bit < 128) { c = C_LIME;    et = L"güçlü"; }
    else                { c = C_YESIL;   et = L"çok güçlü"; }

    yazi(f_normal, C_SOLUK, SAG_X, GUC_Y - 4, L"Güç");
    yuvarlak(R(SAG_X + 44, GUC_Y + 2, 220, 8), 4, C_KART2, C_KART2);
    int dolu = (int)(220 * fmin(bit / 160.0, 1.0));
    gecis_yuvarlak(R(SAG_X + 44, GUC_Y + 2, dolu, 8), 4, karis(c, C_KART, 0.6),
                   karis(c, C_KART, 0.3), c);
    swprintf(t, 64, L"%.0f bit · %ls", bit, et);
    yazi_kutu(f_kalin, c, R(SAG_X + 270, GUC_Y - 5, SAG_W - 270, 22), DT_RIGHT | DT_SINGLELINE, t);
}

static int kilit_ms(int satir, int j, int n)
{
    return 100 + satir * 70 + j * 380 / (n ? n : 1);
}

static void cip(int y, const wchar_t *s, COLORREF yazi_rengi, COLORREF ic)
{
    int w = yazi_genislik(f_kucuk, s) + S(20);
    RECT r;
    r.right = S(SAG_X + SAG_W - 16);
    r.left = r.right - w;
    r.top = S(y + 7);
    r.bottom = S(y + SATIR_H - 9);
    yuvarlak(r, 6, ic, ic);
    yazi_kutu(f_kucuk, yazi_rengi, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE, s);
}

static void ciz_liste(void)
{
    yuvarlak(R(SAG_X, LISTE_Y, SAG_W, LISTE_H), 12, C_KART, C_KENAR);

    SelectObject(dc, f_mono);
    TEXTMETRICW tm;
    SIZE cs;
    GetTextMetricsW(dc, &tm);
    GetTextExtentPoint32W(dc, L"W", 1, &cs);

    int gecen = (int)(GetTickCount() - anim_bas);
    int an = (int)strlen(U.alfabe);

    for (int i = 0; i < SIFRE_ADET; i++) {
        int y = LISTE_Y + 8 + i * SATIR_H;
        RECT rr = R(SAG_X + 8, y, SAG_W - 16, SATIR_H - 2);
        int vurgu = hover == H_SATIR + i;

        if (kopyalanan == i)  yuvarlak(rr, 8, RGB(22, 46, 36), RGB(22, 46, 36));
        else if (vurgu)       yuvarlak(rr, 8, C_KART2, C_KART2);

        wchar_t no[4];
        swprintf(no, 4, L"%d", i + 1);
        yazi_kutu(f_kucuk, C_SOLUK2, R(SAG_X + 8, y, 34, SATIR_H - 2),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, no);

        SelectObject(dc, f_mono);
        const char *s = U.sifre[i];
        int n = (int)strlen(s);
        int px = S(SAG_X + 44), py = S(y) + (S(SATIR_H - 2) - tm.tmHeight) / 2;
        for (int j = 0; j < n; j++) {
            char ch = s[j];
            COLORREF renk = karakter_rengi(ch);
            if (animasyon && gecen < kilit_ms(i, j, n)) {
                ch = U.alfabe[sus() % (unsigned)an];
                renk = C_SOLUK2;
            } else if (surukle) {
                renk = karis(renk, C_KART, 0.6);     /* yeni uzunluk bekleniyor */
            }
            SetTextColor(dc, renk);
            TextOutA(dc, px + j * cs.cx, py, &ch, 1);
        }

        if (kopyalanan == i)  cip(y, L"✓ Kopyalandı", C_YESIL, RGB(28, 64, 46));
        else if (vurgu)       cip(y, L"Kopyala", C_YAZI, RGB(56, 60, 82));
    }
}

static void ciz_buton(void)
{
    RECT r = R(SAG_X, BUTON_Y, SAG_W, BUTON_H);
    COLORREF a = C_CAM, b = C_MOR, c = C_PEMBE;
    if (basili == H_BUTON && hover == H_BUTON) {
        a = karis(a, 0, 0.2); b = karis(b, 0, 0.2); c = karis(c, 0, 0.2);
    } else if (hover == H_BUTON) {
        a = karis(a, RGB(255, 255, 255), 0.12);
        b = karis(b, RGB(255, 255, 255), 0.12);
        c = karis(c, RGB(255, 255, 255), 0.12);
    }
    gecis_yuvarlak(r, 10, a, b, c);
    yazi_kutu(f_buton, RGB(255, 255, 255), r, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
              L"Yeni şifreler üret");
}

static void ciz_durum(void)
{
    wchar_t t[128];
    RECT r = R(SAG_X, DURUM_Y, SAG_W, 18);
    if (pano_kalan > 0) {
        swprintf(t, 128, L"✓ %d. şifre panoda · %d sn sonra temizlenecek", pano_no, pano_kalan);
        yazi_kutu(f_kucuk, karis(C_YESIL, C_ARKA, 0.2), r, DT_CENTER | DT_SINGLELINE, t);
    } else {
        yazi_kutu(f_kucuk, C_SOLUK2, r, DT_CENTER | DT_SINGLELINE,
                  L"Enter: yeni şifreler   ·   Tıkla veya 1–5: kopyala   ·   ← →: uzunluk");
    }
}

static void ciz(HDC hedef)
{
    RECT ic;
    GetClientRect(pencere, &ic);
    int w = ic.right, h = ic.bottom;

    HDC mem = CreateCompatibleDC(hedef);
    HBITMAP bmp = CreateCompatibleBitmap(hedef, w, h);
    HGDIOBJ eski_bmp = SelectObject(mem, bmp);
    HGDIOBJ eski_font = SelectObject(mem, GetStockObject(SYSTEM_FONT));
    dc = mem;
    SetBkMode(dc, TRANSPARENT);

    dolgu(ic, C_ARKA);
    ciz_baslik();
    ciz_kaynaklar();
    ciz_ayarlar();
    ciz_liste();
    ciz_buton();
    ciz_durum();

    BitBlt(hedef, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, eski_font);
    SelectObject(mem, eski_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

/* ================================================================== */
/* Davranış                                                             */
/* ================================================================== */

static void yenile(void) { InvalidateRect(pencere, NULL, FALSE); }

static int anim_suresi(void)
{
    int n = (int)strlen(U.sifre[0]);
    return kilit_ms(SIFRE_ADET - 1, n - 1, n) + 60;
}

static void yeni_uret(void)
{
    U.uzunluk = ayar_uzunluk;
    memcpy(U.sinif, ayar_sinif, sizeof U.sinif);
    U.fare = fare;
    U.fare_n = fare_n;

    if (!entropi_uret(&U)) {
        MessageBoxW(pencere, L"Kriptografik altyapı (BCrypt) başlatılamadı.",
                    L"Hata", MB_ICONERROR);
        return;
    }
    SecureZeroMemory(fare, sizeof fare);
    fare_n = 0;

    kopyalanan = -1;
    animasyon = 1;
    anim_bas = GetTickCount();
    SetTimer(pencere, T_ANIM, 16, NULL);
    yenile();
}

static void pano_bayrak(const wchar_t *ad)
{
    UINT bicim = RegisterClipboardFormatW(ad);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    if (!bicim || !g) { if (g) GlobalFree(g); return; }
    DWORD *p = GlobalLock(g);
    if (p) { *p = 0; GlobalUnlock(g); }
    if (!SetClipboardData(bicim, g)) GlobalFree(g);
}

/* Şifreyi panoya yaz; Windows pano geçmişine ve buluta eklenmesin. */
static int pano_yaz(const char *s)
{
    size_t n = strlen(s) + 1;
    if (!OpenClipboard(pencere)) return 0;
    EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(WCHAR));
    WCHAR *w = g ? GlobalLock(g) : NULL;
    if (!w) {
        if (g) GlobalFree(g);
        CloseClipboard();
        return 0;
    }
    for (size_t i = 0; i < n; i++) w[i] = (WCHAR)(unsigned char)s[i];
    GlobalUnlock(g);
    int ok = SetClipboardData(CF_UNICODETEXT, g) != NULL;
    if (!ok) GlobalFree(g);
    pano_bayrak(L"ExcludeClipboardContentFromMonitorProcessing");
    pano_bayrak(L"CanIncludeInClipboardHistory");
    pano_bayrak(L"CanUploadToCloudClipboard");
    CloseClipboard();
    pano_sira = GetClipboardSequenceNumber();
    return ok;
}

static void kopyala(int i)
{
    if (i < 0 || i >= SIFRE_ADET || !pano_yaz(U.sifre[i])) return;
    kopyalanan = i;
    SetTimer(pencere, T_PARLA, 1500, NULL);
    pano_no = i + 1;
    pano_kalan = PANO_SURE;
    SetTimer(pencere, T_PANO, 1000, NULL);
    yenile();
}

static void uzunluk_degistir(int L, int uret)
{
    if (L < SIFRE_MIN) L = SIFRE_MIN;
    if (L > SIFRE_MAKS) L = SIFRE_MAKS;
    if (L != ayar_uzunluk) {
        ayar_uzunluk = L;
        mono_ayarla();
        yenile();
    }
    if (uret) yeni_uret();
}

static void surgu_tasi(int fx)
{
    int x = MulDiv(fx, 96, dpi);
    double t = (double)(x - SAG_X) / SAG_W;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    uzunluk_degistir(SIFRE_MIN + (int)lround(t * (SIFRE_MAKS - SIFRE_MIN)), 0);
}

static void sinif_degistir(int i)
{
    int acik = 0;
    for (int k = 0; k < 4; k++) acik += ayar_sinif[k];
    if (ayar_sinif[i] && acik == 1) return;     /* en az bir sınıf açık kalmalı */
    ayar_sinif[i] = !ayar_sinif[i];
    yeni_uret();
}

static int vur(int fx, int fy)
{
    int x = MulDiv(fx, 96, dpi), y = MulDiv(fy, 96, dpi);
    if (x >= SAG_X - 10 && x <= SAG_X + SAG_W + 10 && y >= SURGU_Y - 14 && y <= SURGU_Y + 18)
        return H_SURGU;
    for (int i = 0; i < 4; i++) {
        int ax = SAG_X + i * (ANAHTAR_W + 10);
        if (x >= ax && x < ax + ANAHTAR_W && y >= ANAHTAR_Y && y < ANAHTAR_Y + ANAHTAR_H)
            return H_ANAHTAR + i;
    }
    for (int i = 0; i < SIFRE_ADET; i++) {
        int sy = LISTE_Y + 8 + i * SATIR_H;
        if (x >= SAG_X + 8 && x < SAG_X + SAG_W - 8 && y >= sy && y < sy + SATIR_H - 2)
            return H_SATIR + i;
    }
    if (x >= SAG_X && x < SAG_X + SAG_W && y >= BUTON_Y && y < BUTON_Y + BUTON_H)
        return H_BUTON;
    return H_YOK;
}

static void boyut_ayarla(void)
{
    RECT r = { 0, 0, S(PENCERE_W), S(PENCERE_H) };
    AdjustWindowRectExForDpi(&r, STIL, FALSE, 0, (UINT)dpi);
    int w = r.right - r.left, h = r.bottom - r.top;

    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(pencere, MONITOR_DEFAULTTONEAREST), &mi);
    int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2;
    int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    SetWindowPos(pencere, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void koyu_baslik(void)
{
    BOOL koyu = TRUE;
    COLORREF arka = C_ARKA, yazi_r = C_YAZI;
    DwmSetWindowAttribute(pencere, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &koyu, sizeof koyu);
    DwmSetWindowAttribute(pencere, 35 /* DWMWA_CAPTION_COLOR */, &arka, sizeof arka);
    DwmSetWindowAttribute(pencere, 36 /* DWMWA_TEXT_COLOR */, &yazi_r, sizeof yazi_r);
}

/* ================================================================== */
/* Pencere yordamı                                                      */
/* ================================================================== */

static LRESULT CALLBACK pencere_yordami(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hd = BeginPaint(h, &ps);
        ciz(hd);
        EndPaint(h, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);

        /* Entropi: her hareketi konum + yüksek çözünürlüklü zamanla kaydet. */
        if (fare_n < FARE_MAKS) {
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            fare[fare_n].x = x;
            fare[fare_n].y = y;
            fare[fare_n].zaman = (uint64_t)t.QuadPart;
            fare_n++;
        }
        if (!fare_izleniyor) {
            TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, h, 0 };
            TrackMouseEvent(&tme);
            fare_izleniyor = 1;
        }
        if (surukle) surgu_tasi(x);

        int yeni = vur(x, y);
        if (yeni != hover || fare_n <= FARE_HEDEF) {
            hover = yeni;
            yenile();
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        fare_izleniyor = 0;
        hover = H_YOK;
        yenile();
        return 0;

    case WM_LBUTTONDOWN:
        SetFocus(h);
        basili = vur(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (basili == H_SURGU) {
            surukle = 1;
            SetCapture(h);
            surgu_tasi(GET_X_LPARAM(lp));
        }
        yenile();
        return 0;

    case WM_LBUTTONUP: {
        int hedef = vur(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (surukle) {
            surukle = 0;
            ReleaseCapture();
            yeni_uret();
        } else if (hedef == basili) {
            if (hedef >= H_ANAHTAR && hedef < H_ANAHTAR + 4) sinif_degistir(hedef - H_ANAHTAR);
            else if (hedef >= H_SATIR && hedef < H_SATIR + SIFRE_ADET) kopyala(hedef - H_SATIR);
            else if (hedef == H_BUTON) yeni_uret();
        }
        basili = H_YOK;
        yenile();
        return 0;
    }

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, (hover != H_YOK || surukle) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;

    case WM_KEYDOWN:
        if (wp == VK_RETURN || wp == VK_SPACE) yeni_uret();
        else if (wp == VK_LEFT)  uzunluk_degistir(ayar_uzunluk - 1, 1);
        else if (wp == VK_RIGHT) uzunluk_degistir(ayar_uzunluk + 1, 1);
        else if (wp >= '1' && wp < '1' + SIFRE_ADET) kopyala((int)(wp - '1'));
        else if (wp >= VK_NUMPAD1 && wp < VK_NUMPAD1 + SIFRE_ADET) kopyala((int)(wp - VK_NUMPAD1));
        else if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) kopyala(0);
        else if (wp == VK_ESCAPE) DestroyWindow(h);
        return 0;

    case WM_TIMER:
        if (wp == T_ANIM) {
            if ((int)(GetTickCount() - anim_bas) > anim_suresi()) {
                animasyon = 0;
                KillTimer(h, T_ANIM);
            }
        } else if (wp == T_PARLA) {
            kopyalanan = -1;
            KillTimer(h, T_PARLA);
        } else if (wp == T_PANO) {
            if (--pano_kalan <= 0) {
                KillTimer(h, T_PANO);
                pano_kalan = 0;
                /* Pano hâlâ bizim şifremizi tutuyorsa temizle. */
                if (GetClipboardSequenceNumber() == pano_sira && OpenClipboard(h)) {
                    EmptyClipboard();
                    CloseClipboard();
                }
            }
        }
        yenile();
        return 0;

    case WM_DPICHANGED: {
        dpi = HIWORD(wp);
        fontlari_yap();
        ikon_yukle();
        RECT *r = (RECT *)lp;
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        yenile();
        return 0;
    }

    case WM_DESTROY:
        SecureZeroMemory(&U, sizeof U);
        SecureZeroMemory(fare, sizeof fare);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* ================================================================== */
/* Giriş noktası                                                        */
/* ================================================================== */

static void palet_hazirla(void)
{
    static const COLORREF duraklar[] = {
        RGB(30, 27, 75), RGB(59, 130, 246), RGB(34, 211, 238),
        RGB(74, 222, 128), RGB(250, 204, 21), RGB(249, 115, 22)
    };
    const int nd = (int)(sizeof duraklar / sizeof duraklar[0]);
    for (int i = 0; i < 24; i++) {
        double t = (double)i / 23 * (nd - 1);
        int k = (int)t;
        if (k >= nd - 1) k = nd - 2;
        gurultu_palet[i] = karis(duraklar[k], duraklar[k + 1], t - k);
    }
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE onceki, LPSTR komut, int goster)
{
    (void)onceki; (void)komut;
    uyg = hi;

    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    sus_durum ^= (uint64_t)t.QuadPart * 0x2545F4914F6CDD1Dull;

    if (font_var(L"Segoe UI Variable Text")) wcscpy(yazi_tipi, L"Segoe UI Variable Text");
    if (font_var(L"Cascadia Mono"))          wcscpy(mono_tipi, L"Cascadia Mono");
    palet_hazirla();

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = pencere_yordami;
    wc.hInstance = hi;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = L"GercekRastgeleSifre";
    if (!RegisterClassExW(&wc)) return 1;

    pencere = CreateWindowExW(0, wc.lpszClassName, L"Gerçek Rastgele Şifre", STIL,
                              CW_USEDEFAULT, CW_USEDEFAULT, 400, 300, NULL, NULL, hi, NULL);
    if (!pencere) return 1;

    dpi = (int)GetDpiForWindow(pencere);
    koyu_baslik();
    fontlari_yap();
    ikon_yukle();
    boyut_ayarla();
    yeni_uret();

    ShowWindow(pencere, goster);
    UpdateWindow(pencere);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
