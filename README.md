# Esp32-C3-Supermini-Bluetooth-Media-Controller

![Devre şeması ve kablolama](Bluetooth%20Media%20Controller.png)

Bir süredir masaüstünde müzik dinlerken klavyeye uzanmak zorunda kalmadan ses kontrolü yapabileceğim küçük bir cihaz yapmak istiyordum. Evimdeki eski bir rotary encoder, birkaç buton ve ESP32-C3 Super Mini kartıyla bu projeyi hayata geçirdim.

## Fikir

Amaç basitti: Bluetooth ile bağlanabilen, ses artır/azalt, play/pause, sonraki/önceki parça ve durdur tuşlarına sahip küçük bir kontrolcü. Hem bilgisayardan hem telefondan çalışsın istedim.

ESP32-C3 seçtim çünkü küçük, ucuz ve BLE desteği var. Üzerine bir rotary encoder ve 3 buton ekledim.

## Donanım

Bağlantılar gayet basit:

| Pin | Bileşen |
|-----|---------|
| 4 | Encoder CLK |
| 5 | Encoder DT |
| 6 | Encoder butonu (Play/Pause) |
| 7 | Sonraki parça |
| 9 | Durdur |
| 10 | Önceki parça |
| 8 | Kart üzerindeki RGB LED (WS2812) |

## Yazılım

Projeyi PlatformIO ile geliştirdim. Kütüphane olarak **NimBLE-Arduino 2.5.0** kullandım. Burada önemli bir not var: ESP32-C3, Espressif'in eski Bluedroid yığınını desteklemiyor. Sadece NimBLE çalışıyor. Bu konuda biraz zaman kaybettim.

### Encoder titremesi problemi

Rotary encoder okumak görünürden zor. Standart "CLK değiştiğinde oku" yöntemi titremelere yol açıyor. Bunun yerine 4-durum state machine kullandım. CLK ve DT pinlerinin önceki ve mevcut durumunu birleştirip bir tablodan yön bilgisi çekiyorum. 4 birikimli adım = 1 tık. Çok daha kararlı çalışıyor.

### Gecikme kullanmadan tuş gönderme

İlk sürümde `delay(20)` ile tuş basma/bırakma arasında bekliyordum. Bu loop'u bloke ediyordu. Olay kuyruğu kurdum: tuşları sıraya koyuyorum, `loop()` her çevrimde kuyruğu millis() ile yönetiyor.

### HID Report Descriptor

Sadece Consumer Control tuşları tanımladım: ses, oynatma kontrolü. 6 bit giriş + 2 bit dolgu, toplam 1 byte rapor.

## Android 15 ile yaşadığım sorunlar

Burası projenin en çok zaman alan kısmı oldu. Windows'ta hiç sorun yaşamadım, hemen bağlandı. Ama Samsung Galaxy (One UI 8, Android 15) sürekli "Bağlanamadı" veriyordu.

**1. Scan Response kapalı olmalı.** NimBLE 2.5'te `enableScanResponse(true)` ile boş bir scan response paketi gönderiliyor. Android 15 bunu reddediyor. Kapatınca sorun çözüldü.

**2. Bonding açık olmalı.** Bonding kapalıyken Bluetooth kapanıp açıldığında cihaz birbirini tanımıyor ve tekrar eşleştirme gerekiyor. Bonding açık olunca her iki taraf da kimlik bilgisini kaydediyor ve otomatik yeniden bağlantı çalışıyor.

**3. Bağlıyken advertising devam etmeli.** Bunu eklemeyince Windows bağlıyken Android'i göremiyordu. Bu sayede ikisi aynı anda bağlanabiliyor.

### Samsung Bluetooth cache sorunu

Tüm bu değişikliklerden sonra da Android bağlanamadı. Sebep, farklı firmware sürümleriyle yapılan başarısız eşleştirme denemelerinin Samsung'un Bluetooth cache'inde bozuk kayıt bırakmasıydı. Normal "Cihazı unut" bunu temizlemiyor. Çözüm: **Ayarlar → Genel yönetim → Sıfırla → Ağ ayarlarını sıfırla**. Bu işlem WiFi parolalarını da siliyor, bunu hesaba katmak lazım.

## Eşleştirmeleri sıfırlama

Cihaz bir kere eşleştikten sonra farklı bir telefon ya da bilgisayarla kullanmak istersen eski eşleştirmeleri silmen gerekebilir. Bunun için **Next ve Prev butonlarına birlikte 2 saniye basılı tut**. LED 3 kez hızlıca yanıp söner ve tüm eşleştirmeler silinir. Ardından cihaz yeniden eşleşmeye hazır hâle gelir.

## Uyku modu

Bağlantı kurulmadan 2 dakika geçerse cihaz uyku moduna geçer. Uyandırmak için herhangi bir butona basman yeterli.

## Kurulum

1. Bu repoyu klonla.
2. PlatformIO ile aç.
3. Build → Upload.
4. Bluetooth ayarlarından "MediaCtrl" cihazını eşleştir.

## Sonuç

Proje istediğim gibi çalışıyor. Windows ve Android'den aynı anda bağlanabiliyorum, encoder'la ses kontrolü yapabiliyorum, butonlarla parça geçişi yapabiliyorum.

**Öğrendiklerim:**

- ESP32-C3'te Bluedroid yok, sadece NimBLE çalışıyor
- Android 15 BLE güvenlik gereksinimlerini sıkılaştırdı
- Scan response Android 15'i bozuyor, kapalı bırakmak gerekiyor
- Bonding açık olmazsa Bluetooth kapanıp açılınca yeniden eşleştirmek gerekiyor
- Samsung'un Bluetooth cache'i firmware değişikliklerinde birikim yapıyor, ağ sıfırlama çözüyor
