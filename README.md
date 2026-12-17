# HANDS UP — No One Is Untouchable

**Genre:** Open World • Crime • Action • Drama  
**Setting:** San Veyra (Kota Fiksi Amerika Tahun 2004)  
**Platform:** Android Native (`C++17` + `OpenGL ES 3.0` + `OpenSLES` + `NativeActivity`)

## Cerita Utama
Pablo O'conner bukan sekadar anak jalanan yang terseret dunia kriminal — dia adalah kriminal ambisius yang membangun kerajaan kejahatan **Los O'conners** bersama sahabat sekaligus underboss-nya, **Lil Tatang**, sementara **Detective Richard Morrison** dan institusi kepolisian San Veyra yang korup (**Commissioner Henry Wallace** & **Victor Salazar**) terus memburu mereka sepanjang 6 chapter dan 4 ending bercabang.

### Alur 6 Chapter
1. **Chapter 1 — Welcome to Hell:** Bangun kembali Los O'conners, ambil alih distrik Eastside, rampok gudang dock, dan masuk daftar buronan prioritas.
2. **Chapter 2 — Wanted Man:** Penyelidikan Detektif Morrison dimulai; selamatkan anggota geng dan lolos dari pengintaian SUV tak bertanda.
3. **Chapter 3 — Dirty Badges:** Ungkap keterlibatan oknum polisi korup dan jaringan bisnis gelap Victor Salazar di Dermaga 4.
4. **Chapter 4 — Public Enemy:** Siaran berita Channel 4 menayangkan wajah Pablo; pertahankan markas dan hadapi jebakan Morrison.
5. **Chapter 5 — The Betrayal:** Victor mengkhianati Pablo ke SWAT dan geng rival; Tatang mengungkap rahasia besar Wallace.
6. **Chapter 6 — Hands Up:** Konfrontasi terakhir di Salazar Heights menentukan salah satu dari **4 Ending**:
   - **THE KING**
   - **BROTHERS**
   - **BEHIND BARS**
   - **NO MERCY**

## Sistem Polisi & Dunia Kriminal
- **8 Sistem Polisi:** Wanted Level (1–6 Bintang), Police Patrol, Police Investigation (Evidence Meter Morrison), Detective System, Arrest / Hands Up System, Police Radio Dispatch, Channel 4 Live News Ticker, dan Corruption System (suap oknum polisi).
- **Fitur Dunia Kriminal:** 6 properti & bisnis kedok yang bisa dibeli, upgrade Markas Los O'conners (Tier 1–3), rekrut homie, geng rival Eastside Syndicate, dan beragam kendaraan & senjata 3D.

## Build & Validasi
```bash
# Headless C++17 Asset, Animation & Gameplay Validation
g++ -std=c++17 -O2 -Wall -Wextra -Werror tests/test_handsup.cpp -lz -o /tmp/test_handsup
/tmp/test_handsup
```
Build Android APK otomatis via GitHub Actions (`.github/workflows/build-apk.yml`).

Lihat [CREDITS_AND_LICENSES.md](CREDITS_AND_LICENSES.md) untuk daftar lengkap aset 3D CC0 & MIT.
