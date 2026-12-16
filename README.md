# ESP32-C3 ile BLE Medya Kontrolcüsü Yaptım

Rotary encoder ve birkaç butonla Windows, Android ve iOS'ta müzik kontrolü yapabilen bir BLE HID cihazı yaptım. ESP32-C3 Super Mini kullandım.

## Donanım Bağlantıları

| Pin | Bileşen |
|-----|---------|
| 4   | Encoder CLK |
| 5   | Encoder DT |
| 6   | Encoder butonu (Play/Pause) |
| 7   | Sonraki parça butonu |
| 8   | Önceki parça butonu |
| 9   | Durdur butonu |
| 10  | LED |

## Özellikler

- Encoder sağa/sola → ses artır/azalt
- Encoder butonu → Play/Pause
- 3 ayrı buton: Sonraki / Önceki / Durdur
- Aynı anda birden fazla cihaza bağlanabiliyor (Windows + Android)
- LED: yanıp söner = cihaz arıyor, sürekli = bağlandı
- Next+Prev butonlarına 2sn basmak → tüm eşleştirmeleri siliyor

## Kurulum

1. Bu repoyu klonla
2. PlatformIO ile aç
3. Build → Upload
4. Bluetooth ayarlarından "MediaCtrl" cihazını eşleştir

## Kullanılan Kütüphane

```
h2zero/NimBLE-Arduino @ ^2.5.0
```

## Android (Samsung) ile Eşleştirme Notu

Samsung One UI 8 (Android 15) ile bağlantı sorunları yaşadım. Çözüm:

**Ağ ayarlarını sıfırla:**
Ayarlar → Genel yönetim → Sıfırla → Ağ ayarlarını sıfırla

Sonra ESP32'de Next+Prev 2sn basarak sıfırla ve yeniden eşleştir.

> WiFi parolaları da silinir, tekrar bağlanman gerekir.

## Öğrendiğim Önemli Noktalar

- ESP32-C3'te Bluedroid çalışmıyor, sadece NimBLE kullanılabiliyor
- `enableScanResponse(true)` Android 15'i bloke ediyor — kapalı bırakmak gerekiyor
- Bonding açık olmalı — yoksa Bluetooth kapanıp açıldığında otomatik yeniden bağlanmıyor
- Bağlıyken advertising devam etmezse ikinci cihaz bağlanamıyor
- Samsung'un Bluetooth cache'i eski bozuk eşleştirme kayıtlarını biriktiriyor — ağ sıfırlama çözüyor