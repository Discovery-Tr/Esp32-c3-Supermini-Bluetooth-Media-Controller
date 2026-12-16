# ESP32-C3 ile BLE Medya Kontrolcüsü Yaptım

Bir süredir masaüstünde müzik dinlerken klavyeye uzanmak zorunda kalmadan ses kontrolü yapabileceğim küçük bir cihaz yapmak istiyordum. Evimdeki eski bir rotary encoder, birkaç buton ve ESP32-C3 Super Mini kartıyla bu projeyi hayata geçirdim.

---

## Fikir

Amaç basitti: Bluetooth ile bağlanabilen, ses artır/azalt, play/pause, sonraki/önceki parça ve durdur tuşlarına sahip küçük bir kontrolcü. Hem bilgisayardan hem telefondan çalışsın istedim.

ESP32-C3 seçtim çünkü küçük, ucuz ve BLE desteği var. Üzerine bir rotary encoder ve 3 buton ekledim.

---

## Donanım

Bağlantılar gayet basit:

| Pin | Bileşen |
|-----|---------|
| 4   | Encoder CLK |
| 5   | Encoder DT |
| 6   | Encoder butonu (Play/Pause) |
| 7   | Sonraki parça |
| 8   | Önceki parça |
| 9   | Durdur |
| 10  | Durum LED'i |

---

## Yazılım

Projeyi PlatformIO ile geliştirdim. Kütüphane olarak **NimBLE-Arduino 2.5.0** kullandım. Burada önemli bir not var: ESP32-C3, Espressif'in eski Bluedroid yığınını desteklemiyor. Sadece NimBLE çalışıyor. Bu konuda biraz zaman kaybettim.

### Encoder Titremesi Problemi

Rotary encoder okumak görünürden zor. Standart "CLK değiştiğinde oku" yöntemi titremelere yol açıyor. Bunun yerine 4-durum state machine kullandım:

```cpp
static const int8_t ENC_TABLE[16] = {
     0,  1, -1,  0,
    -1,  0,  0,  1,
     1,  0,  0, -1,
     0, -1,  1,  0
};
```

CLK ve DT pinlerinin önceki ve mevcut durumunu birleştirip bu tablodan yön bilgisi çekiyorum. 4 birikimli adım = 1 tık. Çok daha kararlı çalışıyor.

### Gecikme Kullanmadan Tuş Gönderme

İlk sürümde `delay(20)` ile tuş basma/bırakma arasında bekliyordum. Bu loop'u bloke ediyordu. Olay kuyruğu kurdum: tuşları sıraya koyuyorum, `loop()` her çevrimde kuyruğu millis() ile yönetiyor.

### HID Report Descriptor

Sadece Consumer Control tuşları tanımladım — ses, oynatma kontrolü. 6 bit giriş + 2 bit dolgu, toplam 1 byte rapor.

---

## Android 15 ile Yaşadığım Sorunlar

Burası projenin en çok zaman alan kısmı oldu.

Windows'ta hiç sorun yaşamadım, hemen bağlandı. Ama Samsung Galaxy (One UI 8 — Android 15) sürekli "Bağlanamadı" veriyordu.

Çok şey denedim. Sonunda şu üç şeyin kritik olduğunu keşfettim:

**1. Scan Response kapalı olmalı**

```cpp
adv->enableScanResponse(false);
```

NimBLE 2.5'te `enableScanResponse(true)` ile boş bir scan response paketi gönderiliyor. Android 15 bunu reddediyor. Kapatınca sorun çözüldü.

**2. Bonding açık olmalı**

```cpp
NimBLEDevice::setSecurityAuth(true, false, false);
NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
```

Bonding kapalıyken Bluetooth kapanıp açıldığında cihaz birbirini tanımıyor ve tekrar eşleştirme gerekiyor. Bonding açık olunca her iki taraf da kimlik bilgisini kaydediyor ve otomatik yeniden bağlantı çalışıyor. Samsung cache temizlendikten sonra Android 15 ile de sorunsuz çalışıyor.

**3. Bağlıyken advertising devam etmeli**

```cpp
void onConnect(...) override {
    NimBLEDevice::startAdvertising(); // bağlıyken de devam et
}
```

Bunu eklemeyince Windows bağlıyken Android göremiyordu. Bu satırla her ikisi aynı anda bağlanabiliyor.

### Samsung Bluetooth Cache Sorunu

Tüm bu değişikliklerden sonra da Android bağlanamadı. Sebebi: Farklı firmware sürümleriyle yapılan başarısız eşleştirme denemeleri Samsung'un Bluetooth cache'inde bozuk kayıt bırakıyordu. Normal "Cihazı unut" bunu temizlemiyor.

Çözüm şu oldu:

**Ayarlar → Genel yönetim → Sıfırla → Ağ ayarlarını sıfırla**

Bu işlem WiFi parolalarını da siliyor, onu da hesaba katmak lazım. Ama Bluetooth sorununu tamamen çözüyor.

---

## Sonuç

Proje istediğim gibi çalışıyor. Windows ve Android'den aynı anda bağlanabiliyorum, encoder'la ses kontrolü yapabiliyorum, butonlarla parça geçişi yapabiliyorum.

Kodu ve şemayı GitHub'da paylaştım, isteyen kullanabilir.

**Öğrendiklerim:**
- ESP32-C3'te Bluedroid yok, sadece NimBLE çalışıyor
- Android 15 BLE güvenlik gereksinimlerini sıkılaştırdı
- Scan response Android 15'i bozuyor, kapalı bırakmak gerekiyor
- Bonding açık olmazsa Bluetooth kapanıp açılınca yeniden eşleştirmek gerekiyor
- Samsung'un Bluetooth cache'i firmware değişikliklerinde birikim yapıyor — ağ sıfırlama çözüyor

Kaynak kodu: [GitHub linki]