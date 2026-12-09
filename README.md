<p align="center">
  <img src="./mb6-timesync-banner.png" alt="MB6 TimeSync — G-SHOCK MULTI BAND 6" width="900">
</p>

<h1 align="center">MB6 TimeSync</h1>

<p align="center"><strong>G-SHOCK · MULTI BAND 6 · ESP32 · JJY 60 kHz</strong></p>

**Pemancar penyegerak masa 60 kHz berasaskan ESP32 untuk jam Casio yang menyokong penerimaan JJY.**

MB6 TimeSync mendapatkan masa melalui Wi-Fi dan NTP, kemudian menjana isyarat masa gaya JJY melalui antena rod ferrit. Projek ini menyediakan paparan OLED, kawalan melalui pelayar web dan pancaran berjadual untuk kegunaan jarak dekat.

Nama repositori: [`amundead/mb6-timesync-jjy`](https://github.com/amundead/mb6-timesync-jjy).

## Firmware v0.4.9-freq-test — Ujian frekuensi L9110S

Branch [`0.4.9-freq-test`](https://github.com/amundead/mb6-timesync-jjy/tree/0.4.9-freq-test) berasaskan [`0.4.9`](https://github.com/amundead/mb6-timesync-jjy/tree/0.4.9). Ia menggunakan satu timer MCPWM 160 MHz dengan 2667 tick setiap kitaran, untuk pembawa nominal **59,992.50 Hz** (−7.50 Hz daripada sasaran). Versi asal menggunakan 40 MHz dan 666 tick (**60,060.06 Hz**). Nilai ini dikira daripada tetapan timer; frekuensi sebenar pada board perlu diukur.

D25 dan D26 masih bertukar serentak dalam fasa bertentangan, dengan bahagian HIGH 1333 dan 1334 tick (~49.98% dan ~50.02%). Tiada *dead time* ditambah supaya kesan pembetulan frekuensi boleh diuji secara berasingan. Kedua-dua output kekal LOW di antara denyutan JJY, selepas Stop dan semasa deep sleep. Format JJY, jadual dan tetapan sedia ada dikekalkan.

Untuk banding dengan `0.4.9`, guna **Manual TX** dengan wiring, bekalan, jarak dan orientasi jam yang sama. Ulang beberapa kali dan nilai kejayaan daripada **GET** pada jam. Semak **Frames / aborts** dan tab **Log** jika TX terhenti atau ESP32 reset.

### Sambungan L9110S

| ESP32 / komponen | Terminal L9110S |
| --- | --- |
| GPIO25 (D25) | A-IA / A-1A |
| GPIO26 (D26) | A-IB / A-1B |
| Bekalan USB 5 V | VCC |
| GND ESP32 | GND |
| Gelung **0.16 mH** dan kapasitor **45 nF** selari | Kedua-dua hujung gabungan merentasi dua terminal **Motor A** |

**Cabut USB dan buang jumper lama A-IB → GND sebelum menyambung D26.** Jangan sambung terminal Motor A ke GND atau ke rail 5 V. Jangan masukkan 12 V daripada MT3608 ke setup ini. Semak kedua-dua input modul serasi dengan logik ESP32 dan tidak ditarik ke 5 V sebelum menyambung GPIO terus; jika ada *pull-up* 5 V gunakan penimbal aras logik. Pastikan kedua-dua input LOW semasa ESP32 masih reset; modul tanpa pull-up boleh gunakan pull-down luaran pada setiap input supaya tidak terapung. B-IA dan B-IB boleh diikat ke GND jika saluran B tidak digunakan.

Uji tanpa gelung terlebih dahulu. Semak bahawa D25/D26 bertukar secara berlawan semasa **Manual TX** dan kedua-duanya LOW ketika idle/Stop. Uji dengan gelung selepas itu dan awasi pemanasan L9110S, kestabilan 5 V dan reset ESP32. Mod dua fasa boleh menaikkan arus pada gelung yang tiada resistor siri; jarak sync dan suhu operasi perlu disahkan pada pemasangan sebenar.

### Rekod v0.4.8

- Web UI dibahagi kepada Status, Konfig dan Log. Sehingga 12 slot TX harian serta waktu tidur/bangun boleh diubah; log menyimpan 30 rekod terkini.
- Menggunakan LEDC satu output pada GPIO25. Jika kembali ke firmware itu untuk L9110S, tanggalkan D26 daripada A-IB dan sambung **A-IB → GND** sebelum hidupkan.
- Versi diagnostik sebelumnya menambah rekod sebab bangun, betulkan tarikh preview wakeup dan menyediakan ujian 60 saat, yang dikeluarkan daripada v0.4.8.

## Versi induk — v0.4.7, 2 November 2026

Versi **[v0.4.7](https://github.com/amundead/mb6-timesync-jjy/commit/548f5a64f387a78453f9135e79eaf4eaa22bd278)** dibina daripada `0.4.6`. Web UI memperkenalkan checkbox **Auto Deep Sleep 04:10 MY** dan **Auto Wakeup 23:40 MY**, dengan simpanan tetapan yang berbeza mengikut fungsi.

### Perubahan v0.4.7

- **Auto Deep Sleep** hanya berjalan apabila ditanda. Tetapan disimpan dalam Preferences/NVS, key `deepSleep`, namespace `mb6bypass`. Default pemasangan baharu **dan upgrade daripada 0.4.6 ialah OFF** sehingga pengguna menandanya.
- **Auto Wakeup** menggunakan timer ESP32 untuk 23:40 waktu Malaysia yang akan datang. Tetapan disimpan dalam RTC sahaja, bukan NVS. Ia kekal merentas bangun timer deep sleep, tetapi kembali **OFF selepas bekalan putus, brownout, EN/reset atau reboot biasa**. Pengguna boleh menandanya semula selepas peranti hidup.
- Kedua-dua checkbox berasingan. Jika Auto Deep Sleep OFF, peranti kekal berjaga dan timer wakeup tidak digunakan. Jika Auto Deep Sleep ON tetapi Auto Wakeup OFF, peranti tidur tanpa timer bangun.
- Manual TX yang aktif masih ditunggu hingga tamat. Mematikan Auto Deep Sleep membatalkan jadual/pending sleep. Mengaktifkannya pada/selepas 04:10 menjadualkan 04:10 hari berikutnya.
- Web UI/API/Serial status JSON menunjukkan kedua-dua pilihan, status simpanan sleep dan sasaran bangun. Kawalan menggunakan POST dengan token/host validation dan perlindungan terhadap polling lama seperti kawalan jadual.
- Sebelum tidur: TX dibisukan, GPIO25 dipegang LOW dan sumber wakeup lama dinyahaktifkan. Timer 23:40 hanya diaktifkan jika dipilih. Ralat mute, RTC hold, timer stop atau wake timer menghalang masuk deep sleep dan menyekat TX.
- Selepas timer bangun, ESP32 boot semula, menyambung Wi-Fi, mendapatkan NTP dan memulihkan pilihan Auto TX/slot. Wakeup tidak mengaktifkan Auto TX yang sebelumnya OFF; tiada TX sebelum masa NTP sah.
- Profil v0.4.7 asal menggunakan PWM **8-bit, duty 127, idle 0, nominal 60 kHz**; kemas kini terakhir branch itu menukar duty kepada **128 (50%)**. OOK, tempoh TX dan susunan NTP diteruskan daripada 0.4.6.

### Sejarah versi

#### v0.4.4 — deep sleep berjadual dan susunan NTP

- Deep sleep pada **04:10 waktu Malaysia**, selepas sesi Manual yang aktif tamat.
- Sebelum tidur, TX dibisukan dan **GPIO25 dipegang LOW**; OLED dipadamkan dan Wi-Fi dimatikan. Bekalan USB/MT3608 tidak diputuskan secara fizikal.
- Tiada wakeup automatik. OFF/ON USB atau EN/reset diperlukan untuk boot semula. Boot dengan NTP pertama pada/selepas 04:10 menjadualkan tidur pada 04:10 hari berikutnya.
- Pada keadaan branch `0.4.4` yang dirujuk, **SIRIM `ntp1.sirim.my`** ialah pelayan utama dan **Cloudflare `time.cloudflare.com`** backup. Timeout 30 saat setiap pelayan; cuba semula selepas 120 saat jika kedua-duanya gagal.
- Web UI, OLED dan Serial menunjukkan pelayan yang sedang dicuba serta sumber sync terakhir. Auto 8 minit dan Manual 10 minit diteruskan.

#### v0.4.5 — pilihan waktu sync dalam Web UI

- Pilihan berasingan untuk **23:59**, **01:59** dan **03:59**, semuanya waktu Malaysia.
- Pilihan waktu dan status Auto disimpan bersama dalam Preferences dan dipulihkan selepas reboot atau OFF/ON USB.
- Pilihan kosong menyekat Auto pada firmware juga, termasuk arahan Serial `a` dan permintaan API. Manual TX masih tersedia apabila masa NTP dan output sah.
- Paparan **Next auto slot**, OLED dan keputusan memulakan TX menggunakan waktu yang dipilih sahaja.
- Upgrade daripada `0.4.4` memilih ketiga-tiga waktu secara lalai dan memulihkan status Auto lama. Pemasangan baharu bermula dengan Auto OFF.
- Menyahpilih waktu yang sedang memancar menghentikan pancaran Auto itu. Sesi Manual yang aktif kekal dijadualkan hingga tamat; penyimpanan tetapan boleh menjeda bingkai semasa sementara output dibisukan.
- Deep sleep **04:10 MY**, Auto **8 minit**, Manual **10 minit**, serta SIRIM utama / Cloudflare backup diteruskan daripada `0.4.4`.

#### v0.4.6 — PWM LEDC 8-bit

- `setup()`: `ledcAttachChannel(TX_PIN,CARRIER_HZ,8,0)` menggantikan resolusi 1-bit.
- `onEnvelope()`: `ledcWrite(TX_PIN,out.gate?127:0)` menggantikan duty TX 1 pada resolusi lama. Semua laluan mute, Stop dan tidur mengekalkan duty 0.
- Dalam PWM 8-bit, satu tempoh mempunyai **256 langkah**. Duty **127/256 = 49.609375%**, hampir 50%; nilai tepat 50% ialah 128. Profil v0.4.6 menggunakan nilai **127**.
- PWM lama 1-bit dengan duty 1 sudah menghasilkan 50% dalam Arduino ESP32 3.3.12. Perubahan ini menambah resolusi dan mengubah duty sedikit; ia bukan bukti bahawa PWM lama rosak atau jarak pancaran akan meningkat.
- Versi pada komen firmware, Web UI dan Serial ditukar kepada v0.4.6. Komen pendawaian dikemas kini kepada TC4420 + IRFZ44N dan kapasitor semasa.
- Pilihan waktu sync, penyimpanan Preferences, tempoh Auto/Manual, NTP, OOK dan deep sleep diteruskan daripada v0.4.5.


### Rekod perkakasan terdahulu

**Ujian pengguna berjaya: jam menunjukkan L3 semasa penerimaan dan GET selepas selesai sync pada jarak sekitar 4 meter.** Pengguna turut melaporkan penerimaan dari bilik lain dengan pintu tertutup. Ini ialah hasil ujian pada pemasangan dan keadaan rumah tersebut; jangkauan untuk pemasangan lain belum disahkan.

Konfigurasi perkakasan terdahulu menggunakan **USB 5 V → MT3608 sekitar 12 V → litar LC selari**, dengan **transistor 2N2222**, **gelung 0.45–0.48 mH** dan **kapasitor 15 nF (153)**. Arus gelung, voltan puncak Collector dan ketahanan jangka panjang belum direkodkan.

### Firmware dalam repo

| Perkara | Status |
| --- | --- |
| Fail firmware | [`sketch_sep23a2.ino`](./sketch_sep23a2.ino), **v0.4.9-freq-test**; kekalkan `mb6_carrier.h`, `mb6_config.h` dan `mb6_log.h` dalam folder sketch yang sama |
| NTP utama | **SIRIM:** `ntp1.sirim.my` |
| NTP backup | **Cloudflare:** `time.cloudflare.com` |
| Fallback | Jika SIRIM tiada respons selepas **30 saat**, cuba Cloudflare selama 30 saat. Jika kedua-duanya gagal, tunggu **120 saat** sebelum mencuba semula dari SIRIM. |
| Paparan NTP | Msg/Web UI, OLED dan Serial menunjukkan pelayan yang sedang dicuba serta sumber sync terakhir |
| Tempoh dan jadual | Auto **8 minit**, Manual **10 minit**; sehingga 12 waktu HH:MM boleh disunting dalam Konfig |
| Wi-Fi / sleep | Wi-Fi aktif ketika berjaga. Waktu tidur/bangun boleh diubah. Auto Deep Sleep menunggu TX tamat; tanda Auto Wakeup kembali OFF selepas bekalan putus/reset biasa. |
| Pengesahan | Ujian host MCPWM (simulasi), jadual, sleep/wake, log dan Web UI lulus. Compile Arduino ESP32 dan ujian perkakasan v0.4.9-freq-test belum disahkan. |

Firmware repo menggunakan **SIRIM sebagai pelayan utama** dan **Cloudflare sebagai backup**. MY Pool telah dikeluarkan daripada konfigurasi. Ia menggunakan **NTP/SNTP biasa, bukan NTS**. SSID dan kata laluan dalam versi GitHub ialah placeholder yang perlu diisi sebelum upload.

## Ciri utama

- Pembawa sekitar **59,992.50 Hz** melalui GPIO25 dan GPIO26 berlawan fasa semasa TX.
- Masa NTP melalui Wi-Fi, dengan **SIRIM utama / Cloudflare backup** dan paparan sumber NTP.
- OLED I2C **1.3 inci, 128 × 64**, menggunakan pemacu SH1106 dan pustaka Adafruit SH110X.
- Paparan masa Malaysia, status Wi-Fi/NTP, mod operasi, status TX, alamat IP dan jadual seterusnya.
- Ikon Wi-Fi, masa/NTP dan antena pada OLED.
- Web UI untuk pancaran manual, Auto ON/OFF, Stop TX dan permintaan NTP.
- Pancaran **manual 10 minit** dan **auto 8 minit** setiap sesi.
- Sehingga 12 waktu sync berbentuk input teks dan checkbox; klik Simpan konfigurasi untuk menyimpan dalam Preferences.
- Checkbox Auto Deep Sleep dan waktu boleh diubah (lalai **04:10 MY**); tunggu TX tamat, kemudian tidur.
- Checkbox Auto Wakeup dan waktu boleh diubah (lalai **23:40 MY**). Waktu disimpan dalam flash; tanda checkbox kekal melalui timer wake dan kembali OFF selepas bekalan putus atau reset biasa.
- Status Web UI/JSON/Serial memaparkan jadual tidur dan bangun; tab Log menyimpan 30 rekod terkini.
- Kawalan tambahan melalui Serial Monitor.
- TX ditahan apabila masa NTP belum sah atau sudah melebihi had usia firmware.

> `NTP:OK` bermaksud ESP32 menerima masa rangkaian. `TX:FRAME` bermaksud firmware sedang menjana bingkai pancaran. Kedua-duanya bukan pengesahan bahawa jam berjaya sync; semak keputusan penerimaan pada jam sendiri.

## Rujukan perkakasan terdahulu — TC4420 + IRFZ44N

| Bahagian | Sambungan / nilai |
| --- | --- |
| Input TC4420 | GPIO25 → 1 kΩ → Pin 2 INPUT; INPUT → 10 kΩ → Common GND |
| Bekalan TC4420 | Pin 1 dan 8 → sekitar 12 V; Pin 4 dan 5 → Common GND |
| Output TC4420 | Pin 6 dan 7 disatukan → Gate IRFZ44N; Pin 3 NC tidak disambung |
| IRFZ44N | Source → GND; Drain → T2. Semak datasheet model sebenar; jangan keliru dengan IRLZ44N. |
| LC selari | Gelung sekitar **0.47 mH** bersama **153 (15 nF) + 101 (100 pF) + 221 (220 pF)**, semuanya antara **T1 (+12 V)** dan **T2 (Drain)** |
| Jumlah kapasitor LC | **15.32 nF nominal**; resonans LC ideal sekitar **59.31 kHz** sebelum kesan parasit/toleransi. Pembawa firmware kekal nominal 60 kHz. |
| Bypass TC4420 | **333 (33 nF) + 105 (1 µF)** selari antara VDD dan GND, dekat cip; bukan sebahagian daripada kapasitor LC |
| LED pilihan | GPIO25 → 220 Ω → Anod; Katod → Common GND |
| OLED | SH1106, 3.3 V; SDA21 dan SCL22 |

TC4420 tidak menyongsangkan input: GPIO25 LOW sepatutnya mematikan MOSFET. Pertukaran kepada pemacu ini dilaporkan menurunkan jarak daripada sekitar 7 m pada 2N2222 kepada sekitar 1.5 m; perubahan PWM v0.4.6 **belum diuji untuk membuktikan pemulihan jarak**. Firmware tiada sensor arus, suhu, medan antena atau voltan puncak Drain.

## Perkakasan lama — 2N2222

**Bahagian perkakasan dan langkah pemasangan di bawah ialah rekod konfigurasi 2N2222 terdahulu, sehingga tajuk “Perisian dan pemasangan”. Untuk v0.4.9-freq-test, ikut jadual L9110S di bahagian atas.**

| Bil | Komponen | Spesifikasi / Kod | Fungsi & Titik Sambungan pada Papan Ekspansi |
| --- | --- | --- | --- |
| **1** | **Mikropengawal & Papan Ekspansi** | **ESP32 Dev Board (32-pin) + 32-pin Expansion Board**, mengikut pemasangan pengguna | Hab kawalan dan agihan kuasa/isyarat. D25 ialah isyarat logik 3.3 V. |
| **2** | **Modul Peningkat Voltan** | **MT3608 (Boost Converter)** | VIN+ → 5 V USB; VIN−/VOUT− → GND bersama; VOUT+ sekitar 12 V → litar antena. |
| **3** | **Transistor NPN** | **2N2222** | Suis elektronik *low-side* untuk kawalan isyarat 60 kHz. Sahkan kaki B/C/E mengikut datasheet unit sebenar. |
| **4** | **Perintang Transistor** | **1 kΩ** | Bersiri antara **simpang D25 → resistor 1 kΩ → Base** 2N2222. |
| **5** | **Perintang LED** | **330 Ω** | Bersiri antara **simpang D25 → resistor 330 Ω → anoda (+) LED**. |
| **6** | **LED Indikator** | **LED standard**, warna mengikut pilihan | Mengikuti aktiviti D25; kelipan yang kelihatan ialah sampul denyutan kod masa, bukan pembawa 60 kHz secara langsung. Katoda (−) → GND. |
| **7** | **Gegelung Antena (Induktor L1)** | **Rod ferrit 10 × 100 mm**, dawai enamel **AWG 26**; L1 sekitar **0.45–0.48 mH** | Teras pemancar medan magnet 60 kHz. Dipasang antara VOUT+ dan Collector. |
| **8** | **Kapasitor Tangki LC** | **15 nF**, kod **153** | Selari dengan gelung, antara VOUT+ dan Collector, untuk resonans ideal **hampir 60 kHz**. |
| **9** | **Paparan Status OLED** | **1.3 inci, IIC/I2C, 128 × 64, SH1106** | **VCC → 3.3 V; GND → GND bersama; SDA → D21; SCL/SCK → D22**. |

Peralatan pemasangan tambahan: donut board/perfboard berpad berasingan, terminal skru 2-pin, wayar penghubung dan penyambung yang sepadan. Kedua-dua resistor adalah komponen berasingan; cabang LED tidak menggantikan resistor Base.

Bekalan masuk sistem ialah **USB Micro 5 V pada papan ekspansi 32-pin**. Jumper VCC papan ditetapkan kepada **3.3 V untuk OLED**; sahkan menggunakan label dan ukuran voltan papan sebenar. MT3608 menaikkan voltan untuk **cabang antena sahaja** kepada sekitar 12 V; ESP32 kekal menggunakan USB 5 V dan OLED menggunakan 3.3 V. Pilih expansion board dengan bilangan pin, jarak soket dan susunan pin yang benar-benar sepadan dengan ESP32; jangan paksa board yang tidak sepadan ke soket.

**Catatan pinout:** jika transistor sebenar telah disahkan E–B–C apabila permukaan rata menghadap anda dan kaki ke bawah, gunakan susunan itu. Nama “2N2222” sahaja tidak menjamin urutan E–B–C bagi semua pengeluar atau varian.

ESP32 klasik menggunakan Wi-Fi **2.4 GHz**. Sambungkan kepada rangkaian 2.4 GHz atau SSID gabungan yang menyediakan jalur tersebut.

## Sambungan pin

### OLED

| Pin OLED | Sambungan |
| --- | --- |
| VCC | 3.3 V |
| GND | GND bersama |
| SDA | GPIO21 / D21, pin isyarat S |
| SCK / SCL | GPIO22 / D22, pin isyarat S |

Firmware mencuba alamat I2C `0x3C` dan `0x3D`. Jumper VCC expansion board kekal pada **3.3 V** untuk OLED. Input MT3608 diambil daripada **5 V tetap USB**, bukan baris VCC 3.3 V yang dipilih jumper.

**Model paparan telah disahkan pengguna:** OLED **SH1106 1.3 inci, 128 × 64**. Gunakan `Adafruit_SH1106G` daripada pustaka Adafruit SH110X seperti dalam firmware repo.

### 1. Sumber kuasa dan papan ekspansi

| Dari / tetapan | Sambungan |
| --- | --- |
| USB Micro 5 V | Port USB kuasa pada papan ekspansi 32-pin |
| Jumper papan | Rujukan VCC **3.3 V untuk OLED**, disahkan mengikut label dan ukuran papan |
| Terminal 5 V tetap | Bekalan input MT3608; berasingan daripada VCC yang dipilih jumper |

### 2. Modul peningkat voltan MT3608

| Pin MT3608 | Sambungan |
| --- | --- |
| VIN+ | Terminal 5 V tetap USB pada papan ekspansi |
| VIN− | GND bersama |
| VOUT+ | Sekitar **12 V**, titik **T1** litar LC |
| VOUT− | GND bersama |

### 3. Litar resonans LC selari

| Titik | Komponen yang bersambung |
| --- | --- |
| **T1: VOUT+ sekitar 12 V** | Hujung pertama gelung **dan** kaki pertama kapasitor 15 nF |
| **T2: Collector 2N2222** | Hujung kedua gelung **dan** kaki kedua kapasitor 15 nF |

Gelung dan kapasitor berkongsi **dua titik yang sama, T1 dan T2**. Kedua-duanya selari, dan tiada kaki kapasitor disambung terus ke GND.

### 4. Percabangan isyarat D25

Bina satu simpang pateri pada donut board yang menyatukan **wayar D25**, **kaki 1 resistor 1 kΩ** dan **kaki 1 resistor 330 Ω**.

| Cabang dari simpang D25 | Destinasi |
| --- | --- |
| Resistor **1 kΩ**, kaki 1 → kaki 2 | **Base (B)** 2N2222 sahaja |
| Resistor **330 Ω**, kaki 1 → kaki 2 | **Anoda (+)** LED indikator |

```mermaid
flowchart TD
    D25["GPIO25: isyarat 3.3 V"] --> J["Simpang pateri D25"]
    J --> R1["Resistor 1 kΩ"]
    J --> R2["Resistor 330 Ω"]
    R1 --> B["Base 2N2222"]
    R2 --> LED["Anoda LED"]
    LED --> G["Katoda ke GND bersama"]
```

### 5. Transistor 2N2222 dan LED indikator

| Kaki | Sambungan |
| --- | --- |
| Base (B) | Kaki 2 resistor 1 kΩ |
| Collector (C) | **T2**, hujung kedua LC; **tiada sambungan terus ke GND** |
| Emitter (E) | Rel GND bersama |
| Anoda (+) LED | Kaki 2 resistor 330 Ω |
| Katoda (−) LED | Rel GND bersama |

Base, Collector dan Emitter ialah tiga titik elektrik berasingan. Sahkan pinout daripada nombor penuh dan pengeluar transistor sebenar; rajah ini merujuk kepada fungsi kaki, bukan urutan fizikalnya.

```mermaid
flowchart TD
    T1["T1: VOUT+ sekitar 12 V"] --> L["Gelung 0.45–0.48 mH"]
    T1 --> C["Kapasitor 15 nF"]
    L --> T2["T2: Collector"]
    C --> T2
    T2 --> Q["2N2222: laluan Collector–Emitter"]
    Q --> G["Emitter ke GND bersama"]
```

### 6. Rel ground bersama

Satukan titik berikut pada rujukan GND yang sama:

- **Katoda (−) LED indikator**.
- **Emitter (E) transistor 2N2222**.
- **Wayar GND ESP32**, contohnya pin GND berdekatan baris D25 pada papan ekspansi.
- **MT3608 VIN− dan VOUT−**.
- **OLED GND**.

Pada donut board, gunakan cantuman pateri atau wayar penghubung yang kemas. Semua pad berasingan sehingga disambungkan secara fizikal.

### 7. Paparan OLED 1.3 inci SH1106

| Pin OLED | Sambungan pada papan ekspansi |
| --- | --- |
| VCC | Pin V yang telah disahkan **3.3 V**, atau pin 3V3 tetap |
| GND | GND bersama |
| SDA | D21, pin isyarat S |
| SCL / SCK | D22, pin isyarat S |

LED menunjukkan aktiviti GPIO25, bukan ukuran kekuatan medan atau pengesahan GET pada jam. Pemancaran 60 kHz terlalu pantas untuk dilihat sebagai kelipan individu.

### Penalaan LC untuk 60 kHz

Frekuensi resonans ideal dikira menggunakan:

$$
f_0 = \frac{1}{2\pi\sqrt{LC}}
$$

| Induktans L | Kapasitor C | Frekuensi resonans ideal |
| --- | --- | --- |
| 0.45 mH | 15 nF | ≈61.3 kHz |
| 0.469 mH | 15 nF | ≈60.0 kHz |
| 0.48 mH | 15 nF | ≈59.3 kHz |

Oleh itu, 15 nF dengan 0.45–0.48 mH ialah **talaan hampir 60 kHz**, bukan bukti resonans tepat. Nilai sebenar turut dipengaruhi oleh toleransi kapasitor, ferrit, frekuensi pengukuran dan kapasitans parasit. Pembawa firmware tetap ditetapkan kepada 60 kHz; resonans antena mempengaruhi tindak balas litar terhadap pemacuan itu.

Bacaan terdahulu **5 m wayar = 1.53 mH** dan **15 m = 3.41 mH** merujuk kepada gelung ujian terdahulu. Nilai tersebut tidak digunakan untuk kiraan 15 nF di atas. Tiada nilai mH tunggal yang menjamin jarak 3 atau 4 meter.

### Had litar prototaip

Resistor 1 kΩ pada Base **tidak mengehadkan arus gelung secara langsung**. Gelung ialah beban induktif dan litar LC boleh menghasilkan voltan puncak yang melebihi bekalan 12 V. Kejayaan GET tidak mengesahkan voltan puncak, arus atau ketahanan pemacu.

Pengukuran arus, suhu transistor dan bentuk gelombang Collector masih diperlukan untuk menentukan had arus serta perlindungan yang sesuai pada 60 kHz. Rating voltan transistor dan kapasitor perlu disemak terhadap voltan puncak sebenar. Contohnya, datasheet **P2N2222A onsemi** menyenaraikan VCEO 40 V; angka itu bukan pengesahan model transistor yang dipasang atau rating operasi yang patut dicapai.

Gunakan satu sumber USB 5 V dalam setup ini. Ukur output MT3608 dengan multimeter sebelum menyambung cabang antena. Asingkan laluan sekitar 12 V daripada GPIO, pin kuasa ESP32 dan OLED. Cabut kuasa sebelum mengubah pendawaian atau membuat kerja pateri.

## Panduan pemasangan donut board

Panduan ini memindahkan sambungan prototaip ke perfboard. **Setiap pad donut berasingan**; lubang bersebelahan tidak bersambung secara automatik. Gunakan pateri untuk sambungan dekat dan wayar pendek berpenebat untuk sambungan jauh atau laluan yang bersilang.

Tetapkan dua terminal antena sebagai **T1 = VOUT+ MT3608 sekitar 12 V** dan **T2 = Collector**. Ini ialah label projek yang perlu ditanda pada papan, bukan nombor wajib pada terminal komersial. Semua kerja pematerian dibuat dengan USB dicabut.

### Fasa 1: Pematerian komponen pada donut board

1. **Pasang screw terminal block, klip biru.**

   Letakkan terminal 2-pin di tepi papan supaya skru mudah dicapai. Pastikan jarak pin sepadan dengan lubang sebelum memateri kedua-dua kaki. Tanda T1 dan T2.

2. **Pasang transistor 2N2222.**

   Kenal pasti Emitter (E), Base (B) dan Collector (C) mengikut datasheet unit sebenar. Letakkan transistor di kawasan tengah papan dengan ruang untuk sambungan. Susunan kiri E, tengah B, kanan C hanya digunakan apabila pinout itu telah disahkan.

3. **Pasang resistor 1 kΩ, laluan Base.**

   Letakkan kaki pertama resistor pada titik input D25. Sambungkan kaki kedua resistor ke **Base (B)** dengan pateri atau wayar pendek. Meletakkan kaki pada lubang bersebelahan sahaja tidak membuat sambungan.

4. **Pasang resistor 330 Ω dan LED indikator.**

   Letakkan kaki pertama resistor pada titik input D25. Sambungkan kaki kedua ke **anoda (+)** LED. Pada LED baharu, anoda biasanya kaki panjang; katoda biasanya kaki pendek dan sisi badan yang rata. Jika kaki sudah dipotong, sahkan polariti menggunakan datasheet atau mod diode multimeter.

5. **Bina percabangan isyarat D25.**

   Di sisi pateri, cantumkan **wayar input D25**, **kaki pertama resistor 1 kΩ** dan **kaki pertama resistor 330 Ω** pada satu titik elektrik yang sama. Jangan cantumkan titik ini terus ke Base tanpa resistor.

6. **Bina sambungan GND bersama.**

   Cantumkan **Emitter (E)** dan **wayar GND bersama ESP32/MT3608**. Cantumkan **katoda (−) LED** pada GND yang sama. Gunakan wayar penghubung jika titik-titik itu berjauhan; elakkan timbunan timah yang mudah menyentuh pad lain.

7. **Sambungkan Collector ke terminal antena.**

   Cantumkan **Collector (C)** ke **T2**. T2 menerima hujung kedua gelung dan kaki kedua kapasitor 15 nF.

8. **Bina titik bekalan antena dan sambungan kapasitor.**

   Cantumkan **T1** ke **VOUT+ MT3608 sekitar 12 V**. Pasang kapasitor **15 nF (153)** merentasi **T1 dan T2**, supaya selari dengan gelung. Kedua-dua kaki kapasitor tidak disambung terus ke rel GND. Pastikan T1 terasing daripada D25, Base dan laluan GND.

### Fasa 2: Sambungan antena dan perkakasan luar

9. **Pasang dua hujung gelung pada terminal block.**

   Bersihkan lapisan enamel pada kedua-dua hujung tembaga hingga sentuhan elektrik baik. Longgarkan skru, masukkan **hujung 1 ke T1 (VOUT+ sekitar 12 V)** dan **hujung 2 ke T2 (Collector)**, kemudian ketatkan. Pastikan wayar dikapit kukuh dan tiada tembaga terdedah yang bersentuh antara terminal.

10. **Tentukan panjang wayar penyambung.**

    Potong wayar mengikut kedudukan sebenar papan dan sediakan sedikit ruang untuk membengkok. Gunakan wayar solid-core untuk laluan pada donut board. Untuk header jantan extension board, gunakan penyambung female yang sesuai; jangan bergantung pada wayar kosong yang dicucuk longgar ke header.

### Fasa 3: Sambungan ESP32, extension board dan OLED

11. **Dudukkan ESP32 pada extension board.**

    Dengan kuasa diputuskan, sejajarkan semua pin dan orientasi board dengan soket. Tekan perlahan serta sekata. Pastikan tiada pin tersasar satu lubang atau terlipat.

12. **Sambungkan donut board dan MT3608.**

    | Wayar | Sambungan pada extension board |
    | --- | --- |
    | D25 | Pin **S** pada baris **D25**, lazimnya baris isyarat kuning |
    | GND | Pin **G** pada baris D25 atau mana-mana GND bersama, lazimnya baris hitam |
    | Bekalan antena T1 | MT3608 **VOUT+ sekitar 12 V** |
    | MT3608 VIN+ | Pin atau terminal **5 V tetap USB** |
    | MT3608 VIN−/VOUT− | GND bersama |

    Ikut label sebenar papan, bukan warna sahaja. Jumper VCC kekal **3.3 V** untuk OLED. Bekalan 5 V USB masuk ke MT3608, dan output sekitar 12 V pergi ke T1 antena sahaja.

13. **Pasang OLED I2C.**

    | Pin OLED | Pin extension board |
    | --- | --- |
    | VCC | VCC yang telah disahkan 3.3 V, atau pin 3V3 tetap |
    | GND | GND bersama |
    | SDA | D21, pin isyarat S |
    | SCL / SCK | D22, pin isyarat S |

    Jika D21/D22 tersedia di lebih daripada satu header, rujuk label pin isyarat dan sambungan papan. Jangan sambungkan SDA/SCL ke baris VCC atau GND.

### Fasa 4: Pemeriksaan dan pengujian

14. **Semak sambungan menggunakan multimeter.**

    Dengan USB dicabut, semak keterusan setiap laluan yang sepatutnya bersambung: T1 ke VOUT+ MT3608, T2 ke Collector dan GND ke Emitter/katoda LED. Pastikan kapasitor 15 nF merentasi T1/T2 dan tiada jambatan terus daripada T2 ke GND. Semak D25 ke resistor 1 kΩ dan hujung resistor ke Base. Semak juga cabang resistor 330 Ω ke anoda LED.

    Periksa juga tiada jambatan pateri terus antara laluan **12 V, 5 V, 3.3 V, GND dan D25**. Bacaan melalui resistor atau semikonduktor tidak semestinya bermaksud litar pintas; periksa laluan dan gunakan mod rintangan/diode apabila perlu. Ukur bekalan 3.3 V, 5 V dan output MT3608 sekitar 12 V menggunakan **mod voltan DC**, bukan mod keterusan pada litar berkuasa.

15. **Uji kuasa dan operasi.**

    Untuk operasi konfigurasi ini, gunakan **satu kabel USB Micro 5 V pada papan ekspansi**. Sahkan output MT3608 sekitar 12 V sebelum cabang antena disambung, kemudian putuskan kuasa sebelum melengkapkan sambungan. Semak OLED menyala, Wi-Fi tersambung dan NTP sah. Aktifkan **Manual TX**, tunggu minit penuh seterusnya dan perhatikan penunjuk TX serta LED.

    Kelipan yang kelihatan mengikuti **sampul denyutan kod masa**; mata tidak dapat melihat pembawa 60 kHz secara langsung. Untuk LED biru, nyalaan boleh lebih malap kerana voltan hadapannya. Semak keputusan sync pada jam sendiri. Jika transistor panas atau kuasa tidak stabil, hentikan ujian dan semak arus gelung serta litar pemacu.

## Perisian dan pemasangan

Gunakan Arduino IDE dengan:

- Pakej **esp32 by Espressif Systems**, siri **3.x** untuk firmware **v0.4.9-freq-test** dalam repo.
- **Adafruit GFX Library**.
- **Adafruit SH110X**.
- **Adafruit BusIO**, jika diminta sebagai dependency.

`WiFi`, `WebServer`, `Wire` dan `Preferences` disediakan bersama pakej ESP32. Firmware ini menggunakan API MCPWM ESP-IDF yang dibundel dengan Arduino ESP32 3.x.

1. Letakkan `sketch_sep23a2.ino`, `mb6_carrier.h`, `mb6_config.h` dan `mb6_log.h` dalam folder `sketch_sep23a2`. Buka fail `.ino` dalam Arduino IDE.
2. Pilih board ESP32 klasik yang sepadan, contohnya **ESP32 Dev Module**, serta port USB yang betul.
3. Masukkan SSID dan kata laluan Wi-Fi menggunakan nilai sendiri:

   ```cpp
   constexpr char WIFI_SSID[] = "NAMA_WIFI_2_4GHZ";
   constexpr char WIFI_PASSWORD[] = "KATA_LALUAN_WIFI";
   ```

4. Sambungan pemancar: **D25 → A-IA**, **D26 → A-IB**. Sambungan OLED kekal SDA21 / SCL22. Tempoh Auto **8 minit** dan Manual **10 minit**.
5. Upload firmware melalui port USB pada **ESP32**. Port USB expansion board digunakan untuk kuasa dan tidak semestinya membawa data untuk flashing.
6. Buka Serial Monitor pada **115200 baud**.
7. Tunggu sambungan Wi-Fi dan NTP sebelum memulakan pancaran.

**Sebelum commit ke GitHub, gantikan SSID dan kata laluan sebenar dengan placeholder.** Jika credentials dipindahkan ke fail konfigurasi peribadi, pastikan fail itu dikecualikan daripada Git dan sediakan fail contoh tanpa rahsia.

## Jadual pancaran

Semua waktu jadual berikut ialah **waktu Malaysia, UTC+8**. Waktu tamat ialah penghujung tetingkap; sesi 23:59 melintasi tengah malam.

| Mod | Mula | Tamat | Tempoh |
| --- | --- | --- | --- |
| Auto | 23:59 | 00:07 hari berikutnya | 8 minit |
| Auto | 01:59 | 02:07 | 8 minit |
| Auto | 03:59 | 04:07 | 8 minit |
| Manual | Minit penuh seterusnya selepas arahan diterima | 10 minit selepas mula | 10 minit |

Waktu Auto di dalam jadual di atas ialah nilai lalai. Untuk tambah waktu, buka **Konfig → Jadual TX**, tekan **+ Tambah waktu**, masukkan `HH:MM`, dan tandakan slot yang ingin diaktifkan. Tekan **Buang** jika tidak lagi diperlukan. Setiap waktu mesti unik; hadnya **12 slot**. Tetingkap yang bertindih dikira sebagai satu tempoh TX aktif.

Tandakan **Auto TX** dan tekan **Simpan konfigurasi**. Jika tiada slot aktif, Auto TX OFF walaupun permintaan mencuba menghidupkannya. Memilih semula slot tidak menukar Auto kepada ON dengan sendiri. Selepas Manual tamat, firmware kembali menggunakan tetapan Auto yang disimpan.

Kejayaan penerimaan pada jam tidak membatalkan jadual berikutnya secara automatik kerana pemancar tidak menerima maklum balas daripada jam.

## Masa Malaysia dan JJY

| Bahagian | Zon masa |
| --- | --- |
| Masa OLED dan Web UI | Malaysia, UTC+8 |
| Jadual Auto | Malaysia, UTC+8 |
| Data masa dalam bingkai JJY firmware v0.4.9-freq-test | Jepun, JST / UTC+9 |

Tetapan Home City dan penerimaan radio bergantung pada model jam. Semak manual jam sebelum menukar bandar. Jika jam ditetapkan ke Tokyo, data JST biasa akan menghasilkan masa Tokyo, iaitu satu jam mendahului Malaysia.

Pengubahsuaian khas untuk menghantar masa Malaysia kepada jam yang ditetapkan ke Tokyo perlu dibuat pada pengekodan payload. Ia **bukan tetapan lalai** firmware v0.4.9-freq-test yang dirujuk dalam README ini.

## Penggunaan Web UI

1. Sambungkan telefon atau komputer ke rangkaian setempat yang sama dengan ESP32.
2. Cari IP daripada OLED, senarai peranti DHCP pada router, atau **Serial Monitor 115200 baud**: taip `s` dan lihat nilai `"ip"`. OLED tidak diperlukan untuk mengakses Web UI.
3. Buka `http://<IP-ESP32>`. Semak Wi-Fi dan NTP pada tab **Status**.
4. Di **Konfig**, gunakan **Manual TX**, **Stop TX + Auto OFF** atau **Sync NTP**. Perubahan checkbox dan waktu hanya berkuat kuasa selepas menekan **Simpan konfigurasi**. Jika simpan gagal, tetapan sebelumnya kekal; arahan Stop tetap membatalkan TX dalam RAM dan memberitahu jika Auto OFF gagal disimpan.
5. Di **Log**, semak kejadian terbaru. Web UI hanya boleh dicapai semasa ESP32 berjaga.

Untuk integrasi: `GET /api/status` mengembalikan `slots` (setiap item mengandungi `minute` selepas tengah malam dan `enabled`), `slotLimit`, `sleepMinute` dan `wakeMinute`. `POST /api/control` dengan `cmd=config` menerima `auto`, `sleepOn`, `wakeOn` (0/1), `sleep` dan `wake` (HH:MM), serta `slots` seperti `123:59,001:59` (digit pertama ialah 1=aktif, 0=tidak aktif). Senarai kosong dihantar sebagai `slots=`. Token `X-MB6-Token` dan semakan Host masih diperlukan. `GET /api/log` memulangkan log dan status simpanan. Gunakan Web UI di rangkaian setempat.

## Arahan Serial

| Arahan | Fungsi |
| --- | --- |
| `t` | Mulakan sesi manual |
| `a` | Auto ON; ditolak jika tiada waktu dipilih |
| `o` | Auto OFF |
| `x` | Stop TX dan Auto OFF |
| `s` | Paparkan status |
| `n` | Minta sync NTP |
| `?` | Paparkan bantuan |

## Paparan status

| Status | Maksud |
| --- | --- |
| `WiFi:OK` | ESP32 tersambung kepada Wi-Fi |
| `NTP:OK` | Masa NTP masih memenuhi had usia firmware |
| `TX:FRAME` | Firmware sedang menjana bingkai masa |
| `TX:IDLE` | Tiada bingkai sedang dipancarkan |
| `TX:ERROR` | Terdapat masalah pengawalan output |
| `Next` | Jadual mula auto seterusnya dalam waktu Malaysia |
| `Auto sleep` / `shutdown` | Waktu tidur seterusnya atau status menunggu TX tamat |
| `Wakeup after sleep` | Sasaran pertama selepas waktu tidur seterusnya; dikira semula apabila benar-benar tidur |

Firmware v0.4.9-freq-test meminta NTP setiap satu jam dan menggunakan had usia masa dua jam. Paparan status TX datang daripada keadaan firmware, bukan sensor RF atau pengukuran antena.

## Ujian dengan jam

1. Semak pendawaian dan tunggu `WiFi:OK` serta `NTP:OK`.
2. Letakkan jam dekat dengan gelung untuk ujian awal.
3. Aktifkan Manual TX dan tunggu bingkai mula dipancarkan.
4. Mulakan penerimaan radio manual pada jam mengikut panduan model tersebut.
5. Biarkan jam tanpa bergerak sehingga penerimaan selesai.
6. Semak penunjuk kejayaan seperti `GET`, tarikh penerimaan terakhir dan masa pada jam.
7. Uji jarak secara berperingkat dengan orientasi gelung dan jam yang sama.

### Rekod ujian lapangan

| Tarikh | Pemerhatian pengguna | Skop keputusan |
| --- | --- | --- |
| Ujian prototaip terdahulu | Dua jam dilaporkan berjaya sync | Membuktikan penerimaan pada jam yang diuji ketika itu |
| **15 Oktober 2026** | Penunjuk penerimaan **L3**, diikuti status **GET**, pada jarak sekitar **4 meter** | Kejayaan sync yang diperhatikan pada jam dalam pemasangan pengguna |
| **15 Oktober 2026** | Jam berada di **bilik lain dengan pintu tertutup** dan masih berjaya sync | Pemerhatian persekitaran rumah pengguna; bukan ujian semua jenis dinding atau pintu |

Sasaran asal sekitar 3 meter telah dilepasi dalam ujian yang dilaporkan. L3 ialah penunjuk pada jam, bukan bacaan medan magnet yang ditentukur. Pemancar tidak menerima mesej GET daripada jam secara automatik.

Rekod ini berdasarkan laporan pengguna. Model jam untuk ujian terkini, orientasi, arus antena dan voltan puncak Collector belum dicatat. Jangkauan sebenar bergantung pada antena, pemacu, penerima dan gangguan setempat. Pantau auto sync beberapa malam pada kedudukan yang sama untuk menilai konsistensi.

## Penyelesaian masalah

| Masalah | Semakan |
| --- | --- |
| OLED kosong atau paparan rosak | Semak 3.3 V, GND, SDA/SCL, alamat I2C dan pemacu SH1106; kosongkan buffer dengan `oled.clearDisplay()` sebelum melukis skrin |
| Wi-Fi tidak tersambung | Semak SSID, kata laluan dan ketersediaan jalur 2.4 GHz |
| NTP menunggu / stale | Semak internet, DNS dan UDP port 123; pastikan pelayan yang disemak sepadan dengan versi firmware yang dimuat naik |
| Manual TX ditolak | Semak masa NTP serta status perkakasan/output |
| TX IDLE ketika Auto ON | Semak waktu Malaysia dan tetingkap jadual; Auto ON tidak bermaksud TX berterusan |
| Jam menerima lemah atau gagal | Dekatkan jam, ubah orientasi dan semak sambungan gelung, tala LC, bekalan 5 V dan sambungan L9110S |
| Web UI tidak boleh dibuka | Semak IP semasa, rangkaian setempat dan pengasingan peranti pada guest Wi-Fi |
| Transistor menjadi panas | Hentikan TX dan putuskan kuasa; ukur arus gelung dan semak reka bentuk pemacu |

## Kuasa: Auto Deep Sleep dan Auto Wakeup

Kedua-dua waktu boleh diubah di **Konfig → Kuasa** (lalai 04:10 pagi / 23:40 malam MY). Checkbox berasingan daripada Auto TX. Tekan **Simpan konfigurasi**.

| Auto Deep Sleep | Auto Wakeup | Hasil |
| --- | --- | --- |
| OFF | Mana-mana | Kekal berjaga |
| ON | OFF | Tidur mengikut konfigurasi; bangun melalui OFF/ON USB atau EN/reset |
| ON | ON | Tidur mengikut konfigurasi; RTC menjadualkan waktu bangun pertama selepas peranti tidur |

Auto Deep Sleep dan kedua-dua waktu disimpan dalam NVS. Tanda Auto Wakeup disimpan dalam RTC sahaja, kekal selepas bangun melalui timer dan kembali OFF selepas kuasa terputus, brownout, EN/reset atau reboot biasa. Tandakan semula selepas boot biasa jika mahu meneruskan kitaran automatik.

Jadual tidur memerlukan NTP yang sah sekurang-kurangnya sekali semasa sesi boot; kehilangan Wi-Fi selepas jadual dipasang tidak membatalkannya. Jika masa tidur tiba ketika Manual atau tetingkap Auto aktif, firmware menunggu. Jika waktu bangun sudah berlalu ketika peranti akhirnya tidur, RTC akan menggunakan waktu bangun pada hari berikutnya. Waktu yang sama untuk tidur dan bangun juga bermakna bangun pada hari berikutnya; pilih waktu berbeza jika tidak mahu tidur hampir 24 jam.

Timer RTC menggunakan kiraan tempoh, tidak memerlukan Wi-Fi semasa tidur, dan boleh sedikit tersasar. Kekalkan bekalan USB. Selepas bangun, ESP32 menyambung semula Wi-Fi/NTP sebelum TX. Deep sleep tidak memutuskan kuasa kepada L9110S; GPIO25 dan GPIO26 dipegang LOW semasa tidur.

## Log dan pemulihan kuasa

Tab **Log** memaparkan sehingga **30 rekod terbaru** dan menggantikan rekod paling lama secara automatik. Log meliputi sambungan/putus Wi-Fi, percubaan NTP SIRIM dan Cloudflare, sync/timeout, persediaan tidur, sebab bangun/boot dan ralat firmware yang dikesan. Rekod ditulis ke flash ketika TX tidak aktif atau sebelum tidur; rekod yang sudah ditulis kekal selepas OFF/ON. Rekod terbaru yang masih menunggu simpanan boleh hilang jika bekalan putus tiba-tiba.

Log `POWER_ON` ialah bukti boot biasa selepas kuasa tersedia, termasuk pemasangan pertama. Ia tidak boleh memberitahu bila atau kenapa bekalan sebelumnya terputus. `BROWNOUT` atau sebab watchdog direkod jika dilaporkan oleh ESP32. Kejadian sebelum jam sah dipaparkan dengan masa `--`. **Previous sleep (RTC)** pada tab Status berbeza daripada Log dalam flash; jejak RTC tidak kekal selepas putus kuasa/reset biasa.

## Pengujian v0.4.9-freq-test

Jalankan ujian host dengan Python 3, `g++` dan Node.js:

```sh
python3 tests/check_schedule.py
```

Ujian menggunakan logik/handler firmware sebenar dengan perkakasan simulasi, dan JavaScript sebenar daripada Web UI. Merangkumi migrasi jadual, TX merentas tengah malam, waktu tidur/bangun tersuai, penangguhan tidur sewaktu TX, kegagalan simpan/timer, log 30 rekod selepas simulasi reboot, serta interaksi tab dan penyuntingan. Ujian pembawa mengesahkan satu timer, frekuensi nominal dalam ±8 Hz daripada sasaran, dua output bertentangan dengan beza lebar satu tick, kedua-dua pin LOW selepas mute dan apabila satu output gagal, serta hold kedua-dua GPIO sebelum tidur. Compile penuh Arduino ESP32, bentuk gelombang pada board dan jarak sync v0.4.9-freq-test belum disahkan.

Untuk ujian board berjadual dalam tempoh pendek tanpa butang diagnostik, gunakan **Stop TX + Auto OFF**, pilih waktu tidur beberapa minit ke hadapan serta waktu bangun dua minit selepas itu, tandakan kedua-dua pilihan kuasa, dan simpan. Biarkan USB tersambung. Selepas bangun, semak `wake=TIMER` di Status dan jejak tidur/bangun di Log. Pulihkan jadual sebenar selepas selesai.

## Skop dan pembangunan seterusnya

Projek ini menjana isyarat **gaya JJY pada 60 kHz**. Nama MB6 merujuk kepada sasaran jam; firmware ini tidak menyediakan semua protokol yang disokong Casio Multi Band 6.

Firmware rujukan belum melaksanakan pengendalian leap second penuh dan bingkai khas JJY pada minit 15/45. Oleh itu, ia merupakan simulator prototaip dan bukan pelaksanaan lengkap stesen JJY.

Perkara yang boleh dibangunkan seterusnya:

- Pengukuran arus gelung dan voltan Collector, serta pengesahan perlindungan lonjakan.
- Pengesahan tala LC pada 60 kHz dalam pemasangan sebenar, termasuk toleransi kapasitor dan kesan ferrit.
- Log sesi pancaran dan catatan kejayaan jam yang dimasukkan oleh pengguna.
- Pengesahan jadual tidur/bangun tersuai pada perkakasan sebenar, termasuk GPIO25/GPIO26 LOW, OLED padam dan OFF/ON USB.
- Modem sleep semasa berjaga belum diaktifkan.
- Catatan konsistensi auto sync, konfigurasi akhir antena, dan pemasangan casing dengan sambungan yang kemas.

## Rujukan

- [Tutorial yang dirujuk: ESP32 deep sleep / timer wake — Random Nerd Tutorials](https://randomnerdtutorials.com/esp32-deep-sleep-arduino-ide-wake-up-sources/)
- [ESP32 sleep modes — Espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/sleep_modes.html)
- [GPIO dan RTC hold — Espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/gpio.html)

- [ESP32 datasheet — Espressif](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf)
- [ESP32 MCPWM — Espressif](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32/api-reference/peripherals/mcpwm.html)
- [TC4420/TC4429 datasheet — Microchip](https://ww1.microchip.com/downloads/en/DeviceDoc/21419D.pdf)
- [IRFZ44N datasheet — Infineon](https://www.infineon.com/assets/row/public/documents/24/49/infineon-irfz44n-datasheet-en.pdf)
- [Arduino ESP32: perubahan API 2.x ke 3.x](https://docs.espressif.com/projects/arduino-esp32/en/latest/migration_guides/2.x_to_3.0.html)
- [Adafruit SH110X](https://github.com/adafruit/Adafruit_SH110x)
- [Resonans LC dan kesan pengukuran — Coilcraft](https://www.coilcraft.com/en-us/resources/application-notes/measuring-self-resonant-frequency/)
- [Cloudflare Time Services: NTP](https://developers.cloudflare.com/time-services/ntp/)
- [P2N2222A datasheet — contoh pinout mengikut nombor komponen](https://www.onsemi.com/pdf/datasheet/p2n2222a-d.pdf)
- [Pemacuan beban induktif — Texas Instruments](https://www.ti.com/video/6018730150001)
- [JJY Signal Simulator — inspirasi projek](https://olafkrawczyk.com/journal/jjy-signal-simulator/)

## Lesen

Lesen repositori belum ditetapkan. Tambahkan fail `LICENSE` apabila pemilik projek memilih lesen yang sesuai. Dependency pihak ketiga tertakluk pada lesen masing-masing.

## Fail logo untuk GitHub

| Fail | Lokasi dalam repositori |
| --- | --- |
| README ini | `README.md` di root repo |
| Logo / banner projek | `mb6-timesync-banner.png` di root repo, bersebelahan README |

Letakkan kedua-duanya dengan struktur tersebut supaya laluan `./mb6-timesync-banner.png` dalam README terus merujuk kepada banner yang betul. Banner ini ialah identiti grafik projek DIY MB6 TimeSync; nama G-SHOCK dan MULTI BAND 6 merujuk kepada keluarga jam sasaran.

