<div align="center">

# 🔐 True Random Password

**An offline Windows password generator that builds passwords from physical noise**

C · Win32 · single `.exe` · no dependencies · no network · MIT licensed

[English](#english) · [Türkçe](#turkce)

<img src="docs/ekran.png" alt="True Random Password screenshot" width="760" />

</div>

---

<a id="english"></a>

## 🇬🇧 English

> The app's interface is currently in Turkish. An English / multi-language UI is one of the most welcome contributions.

### What it does

It collects randomness (entropy) from several **physical, unpredictable sources** inside your computer,
mixes them in a single SHA-256 pool, and generates 5 strong passwords of 8–64 characters at a time.
It shows live on screen how much data each source contributed.

| # | Source | Where it comes from |
|---|--------|---------------------|
| 1 | **CPU hardware RNG** | `RDSEED` / `RDRAND`: thermal noise inside the processor |
| 2 | **CPU timing jitter** | Unpredictable variation in memory access times |
| 3 | **Thermal sensors** | Windows "Thermal Zone" sensors (PDH) |
| 4 | **Mouse movement** | Position and timing of your mouse over the window |
| 5 | **Windows CSPRNG** | `BCryptGenRandom`: the operating system's secure random generator |
| 6 | **System state** | PID, high-precision timestamps, memory status, ASLR addresses |

### Why?

- **You don't have to trust a single source.** All sources are combined through a hash function, so a weak or
  broken source cannot make the result worse: the output is at least **as strong as the strongest source**.
  Even if the hardware RNG had a bug or a backdoor, the other sources would still protect the password.
- **No need for online password generators.** The app never opens a network connection and never saves anything.
  Your password never passes through someone else's server.
- **Transparent.** The answer to "where did this password come from?" is on screen: sources, byte counts,
  a live noise visualization and the entropy (bits) per password.
- **Keeps the clipboard clean.** Copied passwords are excluded from Windows clipboard history and cloud clipboard,
  and are cleared automatically after 30 seconds.
- **Educational.** Entropy collection, pooling and unbiased sampling in a small, readable C codebase.

### How it works

```
RDSEED/RDRAND   ─┐
CPU jitter      ─┤
Thermal sensors ─┤  labeled    ┌──────────┐  256-bit  ┌───────────────────┐   unbiased   ┌─────────────┐
Mouse movement  ─┼───────────► │ SHA-256  │ ────────► │ HMAC-SHA256       │ ───────────► │ 5 passwords │
BCryptGenRandom ─┤  inputs     │  pool    │   seed    │ (counter mode)    │   sampling   └─────────────┘
System state    ─┘             └──────────┘           └───────────────────┘
```

- Each source is added to the pool with its own label (domain separation).
- The 256-bit seed from the pool drives an HMAC-SHA256 counter-mode stream.
- Characters are picked with **rejection sampling**, so there is no modulo bias.
- At least one character from every selected class (lowercase, uppercase, digits, symbols) is guaranteed.
- A known `RDRAND` bug on some AMD CPUs (always returning `0xFFFFFFFF`) is detected and that source is ignored.
- The seed and stream key are wiped right after use, mouse data after every generation, and the passwords when
  the window closes, using `SecureZeroMemory`.

### Usage

Download `sifre.exe` from the [Releases](../../releases) page and run it. No installation needed (Windows 10/11, x64).

| Key | Action |
|-----|--------|
| `Enter` / `Space` | Generate new passwords |
| Click or `1`–`5` | Copy that password |
| `Ctrl + C` | Copy the first password |
| `←` `→` | Change length |
| `Esc` | Quit |

Tip: move the mouse over the window a little before generating, so mouse movement is added to the pool too.

### Building

Requires Windows 10/11 and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) or MinGW-w64 (`clang`/`gcc` + `windres`).

```bat
build.bat
```

The script builds a statically linked `sifre.exe`; no external DLLs are needed.

### Files

| File | Contents |
|------|----------|
| `entropi.c` / `entropi.h` | Entropy sources, SHA-256 pool, HMAC stream, password generation |
| `arayuz.c` | Hand-drawn (GDI), dark-themed, DPI-aware Win32 interface |
| `kaynak.rc`, `sifre.manifest`, `sifre.ico` | Icon, version info and DPI settings |
| `build.bat` | Build script |

### Contributing

Contributions are welcome. Open an issue or send a pull request. Some ideas:

- English / multi-language interface
- Command-line version
- Linux / macOS port
- Passphrase (word list) mode

Source identifiers and comments are currently in Turkish; English contributions are perfectly fine.

### License

[MIT](LICENSE): free to use, modify and distribute, including for commercial purposes.

---

<a id="turkce"></a>

## 🇹🇷 Türkçe

### Ne yapar?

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

### Neden?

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

### Nasıl çalışır?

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

### Kullanım

[Releases](../../releases) sayfasından `sifre.exe` dosyasını indir ve çalıştır. Kurulum gerekmez (Windows 10/11, x64).

| Tuş | İşlev |
|-----|-------|
| `Enter` / `Boşluk` | Yeni şifreler üret |
| Tıkla veya `1`–`5` | O şifreyi kopyala |
| `Ctrl + C` | İlk şifreyi kopyala |
| `←` `→` | Uzunluğu değiştir |
| `Esc` | Çık |

İpucu: Üretmeden önce fareyi pencerenin üzerinde biraz gezdirirsen fare kaynağı da havuza katılır.

### Derleme

Gereken: Windows 10/11 ve [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) ya da MinGW-w64 (`clang`/`gcc` + `windres`).

```bat
build.bat
```

Betik `sifre.exe` dosyasını statik olarak derler; harici bir DLL gerekmez.

### Dosyalar

| Dosya | İçerik |
|-------|--------|
| `entropi.c` / `entropi.h` | Entropi kaynakları, SHA-256 havuzu, HMAC akışı, şifre üretimi |
| `arayuz.c` | GDI ile elle çizilen koyu temalı, DPI duyarlı Win32 arayüz |
| `kaynak.rc`, `sifre.manifest`, `sifre.ico` | Simge, sürüm bilgisi ve DPI ayarları |
| `build.bat` | Derleme betiği |

### Katkı

Katkılara açık: issue açabilir ya da pull request gönderebilirsin. Bazı fikirler:

- İngilizce / çok dilli arayüz
- Komut satırı sürümü
- Linux / macOS desteği
- Kelime listesiyle parola cümlesi (passphrase) modu

### Lisans

[MIT](LICENSE): ticari kullanım dahil herkes serbestçe kullanabilir, değiştirebilir ve dağıtabilir.
