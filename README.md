<div align="center">

# 🔐 Gerçek Rastgele Şifre

**Fiziksel gürültüden kriptografik şifre üreten, çevrimdışı Windows uygulaması**

C · Win32 · tek dosya `.exe` · bağımlılık yok · internet yok

<img src="docs/ekran.png" alt="Gerçek Rastgele Şifre ekran görüntüsü" width="760" />

</div>

---

## Ne yapar?

Bilgisayarın içindeki birden fazla **fiziksel ve öngörülemez kaynaktan** rastgelelik (entropi) toplar,
bunları tek bir SHA-256 havuzunda karıştırır ve her basışta 8–64 karakter uzunluğunda 5 güçlü şifre üretir.
Hangi kaynağın ne kadar veri verdiğini ekranda canlı olarak gösterir.

| # | Kaynak | Nereden geliyor |
|---|--------|-----------------|
| 1 | **CPU donanım RNG** | `RDSEED` / `RDRAND`: işlemci çipinin içindeki termal gürültü |
| 2 | **CPU titreşimi** | Bellek erişim sürelerindeki öngörülemez dalgalanma (jitter) |
| 3 | **Sıcaklık sensörü** | Windows "Thermal Zone" sensörleri (PDH) |
| 4 | **Fare hareketi** | Pencere üzerinde gezdirdiğin farenin konumu ve zamanlaması |
| 5 | **Windows CSPRNG** | `BCryptGenRandom`: işletim sisteminin güvenli rastgele sayı üreteci |
| 6 | **Sistem durumu** | PID, hassas zaman damgası, bellek durumu, ASLR adresleri |

## Neden böyle bir uygulama?

- **Tek bir kaynağa güvenmek zorunda değilsin.** Kaynaklar bir hash fonksiyonunda birleştiği için
  biri zayıf ya da bozuk olsa bile sonucu kötüleştiremez; sonuç en az **en güçlü kaynak kadar** güçlüdür.
  Örneğin donanım RNG'sinde bir hata veya arka kapı olsa bile diğer kaynaklar şifreyi korur.
- **Çevrimiçi şifre üreticilere gerek kalmaz.** Uygulama hiçbir ağ bağlantısı açmaz, hiçbir şey kaydetmez.
  Şifren hiçbir zaman başka bir sunucudan geçmez.
- **Şeffaftır.** "Bu şifre nereden geldi?" sorusunun cevabı ekranda: kaynaklar, bayt sayıları,
  canlı gürültü görselleştirmesi ve şifre başına entropi (bit) değeri.
- **Panoyu temiz tutar.** Kopyalanan şifre Windows pano geçmişine ve bulut panosuna eklenmez,
  30 saniye sonra panodan otomatik silinir.
- **Öğreticidir.** Entropi toplama, havuzlama ve önyargısız örnekleme gibi kavramları küçük ve
  okunabilir bir C kod tabanında gösterir.

## Nasıl çalışır?

```
RDSEED/RDRAND   ─┐
CPU titreşimi   ─┤
Sıcaklık        ─┤  etiketli   ┌──────────┐  256 bit  ┌───────────────────┐  önyargısız  ┌─────────┐
Fare hareketi   ─┼───────────► │ SHA-256  │ ────────► │ HMAC-SHA256       │ ───────────► │ 5 şifre │
BCryptGenRandom ─┤  girdiler   │  havuzu  │   tohum   │ (sayaç modu akış) │  örnekleme   └─────────┘
Sistem durumu   ─┘             └──────────┘           └───────────────────┘
```

- Her kaynağın verisi havuza kendi etiketiyle eklenir (alan ayrımı).
- Havuzdan çıkan 256 bitlik tohum, HMAC-SHA256 tabanlı bir sayaç modu akışını besler.
- Karakterler **reddetme örneklemesi** ile seçilir, böylece modulo kaynaklı sapma oluşmaz.
- Seçilen her karakter sınıfından (küçük, büyük, rakam, sembol) en az bir karakter bulunması garanti edilir.
- Bazı AMD işlemcilerdeki bilinen `RDRAND` hatası (hep `0xFFFFFFFF` döndürme) algılanır ve o kaynak yok sayılır.
- Tohum ve akış anahtarı kullanıldıktan hemen sonra, fare verisi her üretimden sonra, şifreler de pencere
  kapanırken `SecureZeroMemory` ile bellekten silinir.

## Kullanım

[Releases](../../releases) sayfasından `sifre.exe` dosyasını indir ve çalıştır. Kurulum gerekmez.

| Tuş | İşlev |
|-----|-------|
| `Enter` / `Boşluk` | Yeni şifreler üret |
| Tıkla veya `1`–`5` | O şifreyi kopyala |
| `Ctrl + C` | İlk şifreyi kopyala |
| `←` `→` | Uzunluğu değiştir |
| `Esc` | Çık |

İpucu: Üretmeden önce fareyi pencerenin üzerinde biraz gezdirirsen fare kaynağı da havuza katılır.

## Derleme

Gereken: Windows 10/11 ve [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) ya da MinGW-w64 (`clang`/`gcc` + `windres`).

```bat
build.bat
```

Betik `sifre.exe` dosyasını statik olarak derler; harici bir DLL gerekmez.

## Dosyalar

| Dosya | İçerik |
|-------|--------|
| `entropi.c` / `entropi.h` | Entropi kaynakları, SHA-256 havuzu, HMAC akışı, şifre üretimi |
| `arayuz.c` | GDI ile elle çizilen koyu temalı, DPI duyarlı Win32 arayüz |
| `kaynak.rc`, `sifre.manifest`, `sifre.ico` | Simge, sürüm bilgisi ve DPI ayarları |
| `build.bat` | Derleme betiği |

---

### English

**Gerçek Rastgele Şifre** ("True Random Password") is an offline Windows password generator written in C/Win32.
It mixes six entropy sources (CPU hardware RNG, CPU timing jitter, thermal sensors, mouse movement,
the Windows CSPRNG and system state) into a SHA-256 pool, then derives passwords through an HMAC-SHA256
stream with unbiased rejection sampling. A weak source cannot make the result worse than the strongest one.
Copied passwords are kept out of clipboard history and cloud clipboard, and are cleared after 30 seconds.
