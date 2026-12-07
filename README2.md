# `gsr-qt` Kapsamlı Özellik ve Yetenek Karşılaştırma Raporu

Bu belge, **`gsr-qt`** projesinin çekirdek **`gpu-screen-recorder`** CLI motoru, kaldırılacak resmi **`gpu-screen-recorder-gtk`** arayüzü ve yeni resmi **`gpu-screen-recorder-ui` (`gsr-ui`)** tam ekran arayüzü karşısında **neleri yapabildiğini**, **neleri yapamadığını** ve mimari farklarını tüm parametre ve yetenek bazında ayrıntılı olarak ortaya koyar.

---

## 1. Karşılaştırılan Sürümler ve Mimari Özet

| Bileşen | İncelenen Sürüm | Durum | Teknoloji / Arayüz Türü | Hedef Kullanım Biçimi |
| :--- | :---: | :--- | :--- | :--- |
| **`gpu-screen-recorder` (Çekirdek CLI)** | **`v6.2.1`** | Aktif (Ana motor) | C (GNU11), FFmpeg, EGL/VAAPI/NVENC/Vulkan, KMS/Wayland/X11/V4L2 | Komut satırı ve tüm arayüzlerin arka plan motoru |
| **`gpu-screen-recorder-gtk`** | **`v5.8.1`** | Kullanımdan kaldırılacak / Resmi eski GUI | C++ / GTK3, `ayatana-appindicator3`, X11 + XDG Portal | Klasik masaüstü penceresi (tek `main.cpp` monolit) |
| **`gpu-screen-recorder-ui` (`gsr-ui`)** | **`v2.0.1`** | Resmi yeni GUI | C++17, özel OpenGL/Wayland/X11 katmanlı (overlay) motor | ShadowPlay tarzı tam ekran oyun içi overlay + video düzenleyici + galeri |
| **`gsr-qt` (Bu Proje)** | **`v1.0.0`** | Aktif | C++20 / Qt6 Widgets (`Network`, `DBus`, `Svg`, `LinguistTools`) | Modern, modüler, KDE Plasma 6 / Wayland odaklı klasik masaüstü penceresi |

> **Sürüm Kaynakları:** `gpu-screen-recorder/meson.build` (`6.2.1`, sistem çıktısı `gsr_version|6.2.1`), `gpu-screen-recorder-gtk/meson.build` (`5.8.1`), `gpu-screen-recorder-ui/meson.build` (`2.0.1`), `gsr-qt/CMakeLists.txt` (`1.0.0`).

---

## 2. Çekirdek CLI (`v6.2.1`) Parametre Bazlı Tam Karşılaştırma Matrisi

Aşağıdaki tablo, `gpu-screen-recorder v6.2.1` motorunun `src/args_parser.c` içinde tanımlı **tüm 40 çalışma parametresi** ile **sorgu bayraklarının** her bir arayüzdeki karşılığını gösterir.

**Gösterge:**
- **Tam**: Arayüzde doğrudan ilgili kontrolü / desteği var.
- **Kısmi**: Kısıtlı alt küme, yalnızca JSON/ek argüman veya dolaylı destek var.
- **Ek CLI**: Doğrudan özel UI alanı yok ama `gsr-qt` içindeki *Ek CLI Argümanları* alanından manuel geçirilebilir.
- **Yok**: Arayüzde desteklenmiyor.

### 2.1. Yakalama, Çözünürlük ve Portal Parametreleri

| CLI Parametresi (`v6.2.1`) | Açıklama | Çekirdek CLI `v6.2.1` | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-w <hedef>` | Monitör, `window`, `focused`, `portal`, `region`, V4L2 kamera yolu | Tam | Tam (V4L2 hariç) | Tam (V4L2 dahil) | **Tam** (Monitör, Portal, Region, Window, Focused, V4L2 kamera) |
| `-region WxH+X+Y` | `-w region` ile bölge koordinatı | Tam | Yok | Tam (görsel bölge seçici ile) | **Kısmi** (UI'da geometri metin alanı var; `CommandBuilder` şu an `-w <WxH+X+Y>` üretiyor, `-w region -region <WxH+X+Y>` değil) |
| `-s WxH` | Çıktı çözünürlüğü ölçekleme | Tam | Tam | Tam | **Tam** (16–16384 spinbox + `focused` zorunluluğu) |
| `-cursor yes\|no` | Fare imlecini kaydetme | Tam | Tam | Tam | **Tam** |
| `-restore-portal-session yes\|no` | Wayland XDG Desktop Portal oturumunu geri yükleme | Tam | Tam | Tam | **Tam** |
| `-portal-session-token-filepath` | Portal oturum token dosyası yolu | Tam | Yok | Tam | **Kısmi** (`AppConfig` JSON ve `CommandBuilder` destekler; UI'da metin kutusu yok) |

### 2.2. Kayıt, Kapsayıcı, Replay Buffer ve Paralel Kayıt Parametreleri

| CLI Parametresi (`v6.2.1`) | Açıklama | Çekirdek CLI `v6.2.1` | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-c <kapsayıcı>` | `mp4`, `mkv`/`matroska`, `webm`, `flv`, `mov`, `ts`/`mpegts`, `m3u8`/`hls`, `whip` | Tam | Tam (`whip` hariç) | Tam (`whip` dahil) | **Tam (dosya kapsayıcıları)** (`whip` canlı yayın hariç; VP8/VP9 için otomatik `webm` koruması) |
| `-o <dosya\|dizin\|url>` | Normal kayıt dosyası, replay dizini veya RTMP/WHIP yayın URL'si | Tam | Tam (dosya + dizin + RTMP URL) | Tam (dosya + dizin + RTMP/WHIP URL) | **Kısmi** (Dosya ve Replay dizini tam; canlı yayın URL modu yok) |
| `-r <2..86400>` | Replay buffer süresi (saniye) | Tam | Tam | Tam | **Tam** |
| `-replay-storage ram\|disk` | Replay belleğini RAM veya disk üzerinde tutma | Tam | Yok | Tam | **Tam** |
| `-restart-replay-on-save yes\|no` | Replay kaydedilince tamponu sıfırlama | Tam | Yok | Tam | **Tam** |
| `-ro <dizin>` | Replay aktifken paralel normal kayıt dizini | Tam | Yok | Tam | **Tam** (Arayüz + IPC + `SIGRTMIN` + D-Bus + Portal kısayolu) |
| `-df yes\|no` | Kayıtları/Replay dosyalarını `YYYY-MM-DD` tarih alt klasörlerine yerleştirme | Tam | Yok (kendi dizin mantığı) | Yok (kendi oyun/tarih klasörleme mantığı) | **Tam** (Normal kayıtta tarih klasörü + Replay'de doğrudan `-df yes`) |

### 2.3. Video Kodlama, Renk, HDR ve Performans Parametreleri

| CLI Parametresi (`v6.2.1`) | Açıklama | Çekirdek CLI `v6.2.1` | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-k <kodek>` | `auto`, `h264`, `hevc`, `av1`, `vp8`, `vp9`, `*_hdr`, `*_10bit`, `*_vulkan` | Tam | Kısmi (eski/temel liste) | Tam | **Tam** (`--info` üzerinden tüm Vulkan/HDR/10-bit kodekler dinamik yüklenir) |
| `-encoder gpu\|cpu` | Donanım GPU veya yazılım CPU (`libx264`) kodlayıcı | Tam | Tam | Tam | **Tam** (`h264_software` otomatik `-k h264 -encoder cpu` eşlemesiyle) |
| `-fallback-cpu-encoding yes\|no` | Donanım kodlayıcı yoksa CPU'ya düşme | Tam | Yok | Tam | **Tam** |
| `-f <1..1000>` | Kare hızı (FPS) | Tam | Tam | Tam | **Tam** |
| `-fm cfr\|vfr\|content` | Kare hızı modu | Tam | Tam | Tam | **Tam** |
| `-bm auto\|qp\|vbr\|cbr` | Bitrate kontrol modu | Tam | Tam | Tam | **Tam** |
| `-q <kalite\|kbps>` | Kalite önayarı (`medium`/`high`/`very_high`/`ultra`) veya CBR kbps | Tam | Tam | Tam | **Tam** |
| `-cr limited\|full` | Renk aralığı (MPEG/JPEG) | Tam | Tam | Tam | **Tam** |
| `-pixfmt yuv420\|yuv444` | Piksel biçimi (YUV 4:2:0 / YUV 4:4:4) | Tam | Yok | Tam | **Tam** (`video_yuv444` bölümüne göre canlı uyumluluk uyarısı ile) |
| `-tune performance\|quality` | Kodlayıcı ayar profili | Tam | Yok | Yok | **Tam** |
| `-keyint <0..500>` | Anahtar kare (keyframe) aralığı (saniye) | Tam | Yok | Yok | **Tam** |
| `-low-power yes\|no` | Düşük güç kodlama (AMD saat düşürme vb.) | Tam | Yok | Tam | **Tam** |
| `-oc yes\|no` | NVIDIA bellek hız aşırtma bayrağı | Tam | Yok | Yok | **Ek CLI** (Özel checkbox yok; ek argümanlardan verilebilir) |
| `-exclude-metadata yes\|no` | Kapsayıcı meta verilerini hariç tutma | Tam | Tam | Tam | **Tam** |
| `-write-first-frame-ts yes\|no` | İlk kare zaman damgasını `.ts` yan dosyasına yazma | Tam | Yok | Yok | **Tam** |

### 2.4. Ses Yakalama, Çoklu İz ve Ses Kodlama Parametreleri

| CLI Parametresi (`v6.2.1`) | Açıklama | Çekirdek CLI `v6.2.1` | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-a <girdi>` (tekrarlanabilir) | Çoklu ses izi, tek izde `|` ile cihaz/uygulama birleştirme | Tam | Tam | Tam | **Tam** (Dinamik iz kartları + kaynak satırları) |
| `device:` / `default_output` / `default_input` | Donanım ses çıkış/giriş cihazları | Tam | Tam | Tam | **Tam** |
| `app:<ad>` (PipeWire) | Uygulama bazlı ses yakalama | Tam | Tam | Tam | **Tam** (Canlı çalışan uygulama listesi + özel uygulama adı girişi) |
| `app-inverse:<ad>` | Seçili uygulamalar dışındaki tüm uygulamaların sesi | Tam | Tam | Tam | **Tam** |
| `name:<başlık>` | Ses izine kapsayıcı içi özel iz adı verme | Tam | Tam | Tam | **Tam** (`|` otomatik sanitize edilir) |
| `-ac aac\|opus\|flac\|mp3` | Ses kodeki seçimi | Tam (`v6.2.1` FLAC'ı geçici Opus'a yönlendirir) | Tam | Tam | **Tam** (FLAC için v6.2.1 yönlendirme uyarılı) |
| `-ab <kbps>` | Ses bitrate (0 = varsayılan, 1–50000 kbps) | Tam | Yok | Yok | **Tam** |

### 2.5. Betikler, Eklentiler, FFmpeg, IPC, Yayın Yetkilendirme ve Hata Ayıklama

| CLI Parametresi (`v6.2.1`) | Açıklama | Çekirdek CLI `v6.2.1` | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :--- | :---: | :---: | :---: | :---: |
| `-sc <betik>` | Kayıt/Replay sonrası çalıştırılacak betik | Tam | Yok | Yok | **Tam** (Varlık ve `+x` izin doğrulamalı) |
| `-p <eklenti.so>` (tekrarlanabilir) | Dinamik `.so` eklenti yükleme | Tam | Yok | Tam | **Tam** (Çoklu `.so` eklenti listesi) |
| `-ffmpeg-opts` | FFmpeg muxer seçenekleri | Tam | Yok | Yok | **Tam** |
| `-ffmpeg-video-opts` | FFmpeg video kodlayıcı seçenekleri | Tam | Yok | Yok | **Tam** |
| `-ffmpeg-audio-opts` | FFmpeg ses kodlayıcı seçenekleri | Tam | Yok | Yok | **Tam** |
| `-ipc <soket_yolu>` | Unix domain socket JSON IPC kontrol sunucusu | Tam | Yok | Yok (kendi daemon/sinyal akışı) | **Tam** (`QLocalSocket` + 64 KB yanıt sınırı + otomatik POSIX sinyal yedekli) |
| `-auth <token>` / `GSR_AUTH` | WHIP canlı yayın Bearer kimlik doğrulaması | Tam | Yok | Tam (`GSR_AUTH` env ile güvenli aktarım) | **Ek CLI** (Canlı yayın arayüzü yok) |
| `-v yes\|no` | Ayrıntılı günlük çıktısı | Tam | Yok | Tam | **Tam** (`-v no` varsayılan; ek CLI ile değiştirilebilir) |
| `-gl-debug yes\|no` | OpenGL hata ayıklama çıktısı | Tam | Yok | Yok | **Ek CLI** |
| `--info`, `--list-audio-devices`, `--list-application-audio` | Sistem ve ses yetenek sorguları | Tam | Tam (`popen` bloklayıcı) | Tam | **Tam** (Asenkron `QProcess`, arayüzü bloklamaz) |
| `--list-capture-options`, `--list-monitors`, `--list-v4l2-devices` | Ek sorgu komutları | Tam | Kısmi | Tam | **Kısmi** (`--info` çıktısındaki tüm monitör/portal/V4L2 verilerini ayrıştırır) |

---

## 3. Çalışma Zamanı Kontrolü (IPC & POSIX Sinyalleri) Karşılaştırması

| Kontrol Yeteneği | Çekirdek CLI `v6.2.1` | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :---: | :---: | :---: | :---: |
| Kaydı güvenli durdurma | `-ipc` (`stop`) / `SIGINT` | `SIGINT` | `SIGINT` | **IPC `stop` + `SIGINT` → `SIGTERM` → `SIGKILL` güvenlik ağı** |
| Kaydı duraklatma / sürdürme | `-ipc` (`set-paused` / `toggle-pause`) / `SIGUSR2` | `SIGUSR2` | `SIGUSR2` | **IPC `set-paused` + `SIGUSR2` yedekli** |
| Tam Replay Buffer kaydetme | `-ipc` (`save-replay`) / `SIGUSR1` | `SIGUSR1` | `SIGUSR1` | **IPC `save-replay` + `SIGUSR1` yedekli** |
| Kısmi Replay (10s, 30s, 1d, 5d, 10d, 30d) | `-ipc` (`save-replay` `seconds`) / `SIGRTMIN+1..6` | Yok | `SIGRTMIN+1..6` | **IPC `save-replay` (herhangi bir özel saniye) + `SIGRTMIN+1..6` yedekli** |
| Özel N saniyelik kısmi Replay (ör. 45 sn, 73 sn) | Yalnızca `-ipc` (`seconds: N`) | Yok | Yok (yalnızca sabit önayarlar) | **Tam** (Saniye seçici ile `-ipc` üzerinden) |
| Replay sırasında paralel kayıt (`-ro`) | `-ipc` (`start/stop/toggle-replay-recording`) / `SIGRTMIN` | Yok | `SIGRTMIN` | **IPC `start/stop-replay-recording` + `SIGRTMIN` yedekli** |
| Canlı IPC soket durum kontrolü | Unix socket bağlantısı | Yok | Yok | **Tam** (Sistem tepsisinden tek tık `Check IPC Status`) |
| Aktif kayıt sırasında çıkış koruması | Sinyal bekleme | Temel kapatma | Arka plan servisi | **Onay diyaloğu + `recordingFinished` beklenerek (12 sn) güvenli çıkış** |

---

## 4. Masaüstü, Arayüz ve Ekosistem Özellikleri Karşılaştırması

| Özellik Alanı | Resmi `-gtk` `v5.8.1` | Resmi `-ui` `v2.0.1` | `gsr-qt` `v1.0.0` |
| :--- | :---: | :---: | :---: |
| **Klasik Masaüstü Penceresi + Menü Çubuğu (`QMenuBar`)** | Pencere var (eski GTK3), menü çubuğu sınırlı | Yok (Tam ekran ShadowPlay overlay) | **Tam** (KDE Plasma global menü uyumlu `QMenuBar`, `Ctrl+Q`, `Ctrl+L`) |
| **Sistem Tepsisi (KDE Plasma 6 SNI)** | `ayatana-appindicator3` (eski GTK3 bağımlı) | Kendi SNI uygulaması | **Tam** (`QSystemTrayIcon`, vektörel SVG durum ikonları, erken açılış yeniden deneme zamanlayıcısı) |
| **Canlı CLI Önizleme ve Süreç Günlüğü** | Yok | Yok | **Tam** (Kabuk uyumlu tırnaklı canlı önizleme, satır kaydırmalı, çift dikey `QSplitter`, oran kalıcılığı) |
| **Ayarları JSON Dışa/İçe Aktarma ve Sıfırlama** | Yok (INI düz metin config) | Yok (düz metin config) | **Tam** (Sürümlenmiş atomik `QSaveFile` JSON + Dışa/İçe Aktar + Sıfırla) |
| **Tek-Örnek (`Single-Instance`) Koruması** | Kısmi | Daemon mimarisi | **Tam** (`org.findowry.gsrqt` D-Bus `ShowWindow()` ile mevcut pencereyi öne getirir) |
| **Global Kısayollar — XDG Portal (`GlobalShortcuts`)** | Kısmi (senkron `g_dbus_connection_call_sync`) | Kullanmıyor (kendi `gsr-global-hotkeys` kök daemon'ı) | **Tam** (Asenkron `PortalShortcuts`, benzersiz oturum token'ı, zaman aşımı kurtarma, `BindShortcuts`) |
| **Global Kısayollar — D-Bus Otomasyon API'si** | Yok | Yok (dahili RPC) | **Tam** (`org.findowry.gsrqt` `/org/findowry/gsrqt`: `ShowWindow`, `ToggleRecording`, `TogglePause`, `SaveReplay`, `SavePartialReplay`, `ToggleParallelRecording`) |
| **Global Kısayollar — Oyun Kolu (Gamepad / Joystick)** | Yok | **Tam** (`GlobalHotkeysJoystick`, `ControllerHotkeys`) | **Yok** |
| **Global Kısayollar — Wayland Doğrudan Evdev (`gsr-global-hotkeys`)** | Yok | **Tam** (Root/proxy daemon ile) | **Yok** (Root gerektirmez; XDG Portal + D-Bus kullanır) |
| **Canlı Yayın (Twitch / YouTube / Özel RTMP / RTMPS)** | **Tam** | **Tam** | **Yok** |
| **WebRTC / WHIP Canlı Yayın (`whip` + `GSR_AUTH`)** | Yok | **Tam** | **Yok** |
| **Ekran Görüntüsü Alma (Tam Ekran / Bölge / Pencere + Pano)** | Yok | **Tam** (`ScreenshotSettingsPage`, `ClipboardWayland`/`X11`) | **Yok** |
| **Görsel Bölge Seçici (Fare ile Dikdörtgen Çizme)** | Yok | **Tam** (`RegionSelectorX11` / `RegionSelectorWayland`) | **Yok** (Manuel `WxH+X+Y` metin girişi) |
| **Dahili Kayıt Galerisi ve Küçük Resimler** | Yok | **Tam** (`RecordedVideosPage`, `RecordedVideoGrid`, `VideoThumbnails`) | **Yok** (Dosya yöneticisinde çıktı klasörünü açar) |
| **Dahili Video Kırpma / Düzenleyici ve Render Kuyruğu** | Yok | **Tam** (`VideoEditorPage`, `VideoPlayerView`, `RenderJobsPage`) | **Yok** |
| **Oyun Adına Göre Otomatik Dosya/Klasör Adlandırma** | Yok | **Tam** | **Yok** (`YYYY-MM-DD` tarih klasörlemesi var) |
| **Klavye/Cihaz LED Kayıt Göstergesi** | Yok | **Tam** (`LedIndicator`) | **Yok** |
| **Çoklu Dil / Yerelleştirme** | İngilizce ağırlıklı | Çoklu dil (`Translation.cpp`) | **İngilizce + Türkçe (`Qt6::LinguistTools`, 332/332 çeviri, otomatik `tr_*` algılama)** |
| **Kod Tabanı Mimarisi ve Otomatik Testler** | Monolitik (`~4.650` satır tek `main.cpp`), test yok | Modüler C++17 overlay, birim test yok | **Modüler C++20/Qt6 (çekirdek + masaüstü + 4 ayrı sekme bileşeni), 6/6 `Qt6::Test` birim test paketi** |

---

## 5. Ayrıntılı Değerlendirme: `gsr-qt v1.0.0` Neleri Yapabiliyor?

`gsr-qt`, klasik masaüstü iş akışını korurken çekirdek `gpu-screen-recorder v6.2.1` motorunun gelişmiş kayıt, ses ve otomasyon gücünü tam olarak ortaya çıkarmak için tasarlanmıştır. Özellikle hem eski `-gtk v5.8.1` hem de yeni `-ui v2.0.1` arayüzlerinde bulunmayan şu yetenekleri sunar:

1. **Çekirdek CLI'ın Gelişmiş Kodlama ve Post-Processing Gücüne Tam Erişim:**
   Resmi `-gtk` ve `-ui` arayüzlerinin hiçbiri `-ab` (ses bitrate), `-tune` (`performance`/`quality`), `-keyint` (keyframe aralığı), `-sc` (kayıt sonrası betik), `-ffmpeg-opts` / `-ffmpeg-video-opts` / `-ffmpeg-audio-opts`, `-write-first-frame-ts` veya serbest *Ek CLI Argümanları* desteği sunmaz. `gsr-qt` bunların tamamını ilk sınıf UI kontrolleriyle ve güvenlik doğrulamalarıyla (`-sc` varlık/`+x` kontrolü, tırnak ve bayrak çakışma kontrolü) yönetir.
2. **Gerçek `-ipc` JSON Soket Kontrolü + POSIX Sinyal Yedekliliği:**
   Hem `-gtk` hem `-ui` süreci ağırlıklı olarak POSIX sinyalleriyle yönetirken, `gsr-qt` doğrudan `gpu-screen-recorder v6.2.1`'in `-ipc` Unix domain soket protokolü üzerinden `stop`, `set-paused`, `save-replay` (özel herhangi bir saniye değeriyle), `start-replay-recording` ve `stop-replay-recording` komutlarını asenkron olarak çalıştırır; soket yanıt vermezse otomatik olarak `SIGINT`, `SIGUSR1`, `SIGUSR2`, `SIGRTMIN..SIGRTMIN+6` sinyallerine düşer.
3. **Resmi `-ui` Olmadan da Modern Replay + Paralel Kayıt (`-ro`) + YUV444 + Vulkan/HDR:**
   Eski `-gtk v5.8.1` arayüzünde hiç bulunmayan RAM/Disk replay depolama (`-replay-storage`), kaydetme sonrası arabellek sıfırlama (`-restart-replay-on-save`), paralel normal kayıt (`-ro`), kısmi replay kaydetme, `yuv444` uyumluluk kontrolü, `-low-power`, `-fallback-cpu-encoding`, `-p` eklentileri ve tüm `*_vulkan` / `*_hdr` / `*_10bit` kodekleri `gsr-qt` içinde tam olarak yer alır.
4. **Şeffaf ve Denetlenebilir Masaüstü Deneyimi:**
   Kullanıcı her an çalışacak gerçek komutu kabuk-uyumlu biçimde alt panelde görebilir, süreç `stdout`/`stderr` günlüklerini canlı izleyebilir, ayarlarını JSON olarak dışa/içe aktarabilir ve standart KDE Plasma 6 tepsisi + global menü + D-Bus (`org.findowry.gsrqt`) + XDG Portal kısayollarıyla kök yetkisi (`root` hotkey daemon) gerektirmeden sistemine entegre edebilir.

---

## 6. Ayrıntılı Değerlendirme: `gsr-qt v1.0.0` Neleri Yapamıyor? (Eksikler ve Sınırlar)

Şeffaf bir değerlendirme için `gsr-qt v1.0.0`'ın **şu an desteklemediği** veya çekirdek CLI / `-gtk` / `-ui` karşısında eksik kaldığı tüm noktalar aşağıda listelenmiştir:

### 6.1. Resmi `-ui v2.0.1` ve `-gtk v5.8.1`'de Olup `gsr-qt`'de Olmayan Özellikler
1. **Canlı Yayın (Livestreaming — RTMP / RTMPS / WHIP):**
   - `-gtk v5.8.1` (Twitch, YouTube, Özel RTMP/RTMPS) ve `-ui v2.0.1` (Twitch, YouTube, Özel RTMP/RTMPS + WebRTC `whip` ve `GSR_AUTH` ortam değişkeni ile token gizleme) canlı yayın sekmesi sunar.
   - `gsr-qt v1.0.0` şu an yalnızca **yerel dosya kaydı** ve **Replay Buffer** odaklıdır; canlı yayın sekmesi ve `-auth` / `GSR_AUTH` / `whip` arayüzü yoktur.
2. **Ekran Görüntüsü (Screenshot) Alma ve Pano Entegrasyonu:**
   - Çekirdek CLI `v6.2.1` (`image_formats`: `jpeg`, `png`) ve resmi `-ui v2.0.1` (`ScreenshotSettingsPage`, Wayland/X11 pano kopyalama) ekran görüntüsü yakalayabilir.
   - `gsr-qt v1.0.0` içinde ekran görüntüsü alma modu yoktur.
3. **Görsel Bölge Seçici (Interactive Region Selector):**
   - Resmi `-ui v2.0.1`, X11 ve Wayland üzerinde fare ile sürükleyip dikdörtgen seçme aracı (`RegionSelectorX11` / `RegionSelectorWayland`) içerir.
   - `gsr-qt v1.0.0` şu an bölge geometrisini (`WxH+X+Y`) yalnızca metin kutusuyla alır.
4. **Dahili Medya Galerisi, Video Oynatıcı ve Video Kırpma Düzenleyicisi:**
   - Resmi `-ui v2.0.1`, kayıtlı videoları küçük resimlerle listeleme (`RecordedVideosPage`), önizleme oynatıcı (`VideoPlayerView`), zaman çizelgesiyle kırpma (`VideoEditorPage`) ve arka plan render kuyruğu (`RenderJobsPage`) sunar.
   - `gsr-qt v1.0.0` hafif bir masaüstü kayıt arayüzü olarak konumlandığı için yerleşik video oynatıcı/düzenleyici içermez; bunun yerine sistem dosya yöneticisinde kayıt klasörünü açar.
5. **Tam Ekran Oyun İçi Overlay, Oyun Kolu (Gamepad) Kısayolları ve LED Göstergesi:**
   - Resmi `-ui v2.0.1`, oyun üzerinde açılan ShadowPlay tarzı overlay, gamepad/joystick kısayolları (`GlobalHotkeysJoystick`), oyun penceresine göre otomatik klasör/dosya adlandırma ve klavye LED göstergesi (`LedIndicator`) sunar.
   - `gsr-qt v1.0.0` standart pencere + sistem tepsisi + bildirim modeli kullanır; oyun içi HUD/overlay veya gamepad kısayolu içermez.

### 6.2. Çekirdek CLI `v6.2.1`'de Olup `gsr-qt`'de Kısmi / Eksik Kalan Teknik Ayrıntılar
1. **Bölge Yakalama Bayrak Biçimi (`-region` vs `-w`):**
   - `gpu-screen-recorder v6.2.1` belge ve `-ui` kullanımında bölge yakalama `-w region -region WxH+X+Y` çiftiyle yapılır.
   - `gsr-qt v1.0.0` içindeki `CommandBuilder` şu an `region` seçildiğinde `-w <WxH+X+Y>` üretmektedir (bu davranışın gelecek sürümde `-w region -region <WxH+X+Y>` biçimine hizalanması gerekir).
2. **`-portal-session-token-filepath` için UI Giriş Alanı Yok:**
   - `AppConfig` JSON dosyasında (`capture.portalSessionTokenPath`) ve `CommandBuilder` içinde desteklenmesine rağmen arayüzde doğrudan seçici/metin kutusu bulunmaz (yalnızca `config.json` elle düzenlenerek kullanılabilir).
3. **`-oc` (NVIDIA Overclock) ve `-gl-debug` için Özel Arayüz Anahtarı Yok:**
   - Bu iki nadir bayrak için ayrı onay kutusu yoktur; kullanıcı isterse *Gelişmiş -> Ek CLI Argümanları* alanından (`-oc yes`, `-gl-debug yes`) manuel geçirebilir.
4. **V4L2 Kamera Mod (Çözünürlük/FPS/Piksel Biçimi) Alt Seçimi:**
   - `GsrInfoParser` `--info` çıktısındaki tüm V4L2 modlarını (`width`, `height`, `fps`, `pixelFormat`) ayrıştırır ve kamera cihaz yolunu (`/dev/video0`) hedef listesine ekler; ancak kamera özelinde mod tablosundan otomatik piksel biçimi/FPS önayar seçimi yapmaz.
5. **Wayland `BindShortcuts` İçin `xdg_foreign` Pencere Ebeveynliği:**
   - X11 oturumunda `x11:<hex-winId>` ebeveyn pencere kimliği gönderilir; Wayland altında özel `Qt6::WaylandClient` private başlıklarına bağımlı olmamak için boş `parent_window` gönderilir.
6. **Dil Desteği Kapsamı:**
   - Resmi `-ui v2.0.1` birden çok topluluk dilini içerirken `gsr-qt v1.0.0` şu an yalnızca **İngilizce** ve **Türkçe** dillerini yerleşik sunar.

---

## 7. Özet: Hangi Araç Ne Zaman Tercih Edilmeli?

- **Oyun içi tam ekran overlay, dahili klip kırpma/galeri, ekran görüntüsü, canlı yayın (Twitch/YouTube/WHIP) veya gamepad kısayolları** istiyorsanız: Resmi **`gpu-screen-recorder-ui` (`v2.0.1`)** en geniş kapsamlı çözümdür.
- **Klasik, hafif, yerel Qt6 masaüstü penceresi + KDE Plasma 6 tepsisi, şeffaf CLI önizlemesi/günlükleri, `-ipc` JSON kontrolü, D-Bus otomasyonu, kayıt sonrası betik (`-sc`), ses bitrate (`-ab`), `-tune`/`-keyint`, FFmpeg bayrakları ve Türkçe/İngilizce arayüz** istiyorsanız: **`gsr-qt` (`v1.0.0`)**, kaldırılacak **`gpu-screen-recorder-gtk` (`v5.8.1`)** arayüzünün çok ötesine geçen ve gelişmiş CLI parametrelerinde resmi `-ui` sürümünü dahi tamamlayan güçlü bir masaüstü alternatiftir.
