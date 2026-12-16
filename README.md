# Esp32-C3-Supermini-Bluetooth-Media-Controller

Bisikletle ya da masaüstünde müzik dinlerken klavyeye uzanmadan kontrol edebileceğim küçük bir cihaz yapmak istiyordum. Evde kalan eski bir rotary encoder, birkaç buton ve **ESP32-C3 Super Mini** kartıyla bu projeyi hayata geçirdik. Sonuçta Windows ve Android'den tanınan, ses ve oynatma kontrolü yapabilen bir **BLE medya kumandası** ortaya çıktı.

![ESP32-C3 Super Mini, rotary encoder ve üç butonun kablolama şeması](./Bluetooth%20Media%20Controller.png)

*Devre şeması ve kablolama*

---

## Projenin Amacı

Amacımız basitti: Bluetooth ile bağlanan, ses artır/azalt, play/pause, sonraki/önceki parça ve durdur tuşlarına sahip küçük bir kontrolcü yapmak. Hem bilgisayardan hem telefondan çalışsın istedik. ESP32-C3'ü seçmemizin sebebi küçük, ucuz olması ve BLE desteğinin bulunması. Üzerine bir rotary encoder ve üç buton ekledik.

## Projenin Öne Çıkan Özellikleri

- **Encoder ile ses kontrolü:** Encoder sağa ve sola çevrildiğinde ses artar ya da azalır.
- **Oynatma tuşları:** Encoder butonu play/pause yapar, diğer iki buton sonraki ve önceki parçaya geçer.
- **Durdur tuşu:** Üçüncü butonla müziği durdurabilirsin.
- **Eşleştirme sıfırlama:** Next ve Prev'e birlikte 2 saniye basılı tutarak eski eşleştirmeleri silebilirsin.
- **Uyku modu:** 2 dakika bağlantı kurulmazsa cihaz uyur, herhangi bir butona basınca uyanır.

---

## Kullanılan Donanım

- **ESP32-C3 Super Mini** kart
- **Rotary encoder** (KY-040 tipi)
- **3 adet buton**
- **USB-C** güç kaynağı

Bağlantılar gayet basit. Encoder'ın CLK ve DT pinleri ile SW (buton) pini, butonların bağlantıları ve GND bağlantısı aşağıdaki gibi:

| Pin | Bileşen |
|-----|---------|
| 4 | Encoder CLK |
| 5 | Encoder DT |
| 6 | Encoder butonu (Play/Pause) |
| 7 | Sonraki parça |
| 9 | Durdur |
| 10 | Önceki parça |
| 8 | Kart üzerindeki RGB LED (WS2812) |

Şemanın SVG hâlini, kodu ve README'yi GitHub reposunda paylaştık: [Esp32-C3-Supermini-Bluetooth-Media-Controller](https://github.com/Discovery-Tr/Esp32-c3-Supermini-Bluetooth-Media-Controller)

---

## Sistem Nasıl Çalışıyor?

1. **Açılış:** Kart açılınca LED dört kez yanıp söner ve cihaz "MediaCtrl" adıyla yayına başlar.
2. **Eşleşme:** Telefon ya da bilgisayar cihazı bulup bağlanır. Bağlantı kurulunca LED sürekli yanar. Cihaz aynı anda yalnızca tek bir cihaza bağlı kalır.
3. **Kontrol:** Encoder ve butonlar, sisteme HID "Consumer Control" tuşları olarak gönderilir. Böylece işletim sistemi bunları standart medya tuşu gibi algılar.
4. **Bağlantı kesilince:** Cihaz yeniden yayına geçer. 2 dakika boyunca bağlantı olmazsa uyku moduna girer.

---

## Yazılım

Projeyi PlatformIO ile geliştirdik. Kütüphane olarak **NimBLE-Arduino 2.5.0** kullandık. Önemli bir not: ESP32-C3, Espressif'in eski Bluedroid yığınını desteklemiyor, sadece NimBLE çalışıyor. Bu konuda biraz zaman kaybettik.

### Encoder titremesi problemi

Rotary encoder okumak görünürden zor. Standart "CLK değiştiğinde oku" yöntemi titremelere yol açıyor. Bunun yerine 4 durumlu bir state machine kullandık. CLK ve DT pinlerinin önceki ve mevcut durumunu birleştirip bir tablodan yön bilgisi çekiyoruz. 4 birikimli adım = 1 tık. Çok daha kararlı çalışıyor.

### Gecikme kullanmadan tuş gönderme

İlk sürümde `delay(20)` ile tuş basma ve bırakma arasında bekliyorduk. Bu da loop'u bloke ediyordu. Bunun yerine bir olay kuyruğu kurduk: tuşlar sıraya konuyor, `loop()` her çevrimde kuyruğu millis() ile yönetiyor.

### HID report descriptor

Sadece Consumer Control tuşlarını tanımladık: ses ve oynatma kontrolü. 6 bit giriş ve 2 bit dolgu, toplam 1 byte rapor.

---

## Android 15 ile yaşadığımız sorunlar

Projenin en çok zaman alan kısmı burası oldu. Windows'a hemen bağlandı. Ama Samsung Galaxy (One UI 8, Android 15) sürekli "Bağlanamadı" diyordu.

**1. Scan Response kapalı olmalı.** NimBLE 2.5'te `enableScanResponse(true)` ile boş bir scan response paketi gönderiliyor. Android 15 bunu reddediyor. Kapatınca sorun çözüldü.

**2. Bonding açık olmalı.** Bonding kapalıyken Bluetooth kapanıp açıldığında cihaz birbirini tanımıyor ve tekrar eşleştirme gerekiyor. Bonding açıkken iki taraf da kimlik bilgisini kaydediyor ve otomatik yeniden bağlantı çalışıyor.

### Samsung Bluetooth cache sorunu

Tüm bu değişikliklerden sonra da Android bağlanamadı. Sebep, farklı firmware sürümleriyle yapılan başarısız eşleştirme denemelerinin Samsung'un Bluetooth cache'inde bozuk kayıt bırakmasıydı. Normal "Cihazı unut" bunu temizlemiyor. Çözüm: **Ayarlar → Genel yönetim → Sıfırla → Ağ ayarlarını sıfırla**. Bu işlem WiFi parolalarını da siliyor, bunu hesaba katmak lazım.

## Eşleştirmeleri sıfırlama

Cihaz aynı anda birden fazla telefona ya da bilgisayara bağlanmaz. Başka bir cihaza geçmek istersen eski eşleştirmeleri silmen gerekir. **Next ve Prev butonlarına birlikte 2 saniye basılı tut.** LED 3 kez hızlıca yanıp söner ve tüm eşleştirmeler silinir. Ardından cihazı yeni telefon ya da bilgisayarla eşleştirebilirsin.

## Nerelerde kullanılabilir?

Cihaz bir Bluetooth klavye gibi davrandığı için medya tuşlarını destekleyen cihazlarla çalışabilir. Kullanım alanları şunlar:

- **Telefon:** Android telefonda müzik ve video uygulamalarını kontrol edebilirsin.
- **Bilgisayar:** Windows'ta ses ve oynatma tuşlarını kullanabilirsin.
- **Televizyon:** Bluetooth kumanda desteği olan akıllı TV'lerde ses ve oynatma tuşları çalışabilir. Uyumluluk televizyona göre değişir.
- **Araç teybi:** Bazı araç teyplerinde Bluetooth HID desteği bulunur. Çoğu araçta ise medya kontrolü başka bir Bluetooth profiliyle yapılır, bu yüzden uyumluluğu aracına göre kontrol etmeni öneririm.

## Sonuç

Proje istediğimiz gibi çalışıyor. Windows ve Android'den bağlanabiliyoruz, encoder ile ses kontrolü yapabiliyoruz, butonlarla parça geçişi yapabiliyoruz.

**Öğrendiklerimiz:**

- ESP32-C3'te Bluedroid yok, sadece NimBLE çalışıyor
- Android 15 BLE güvenlik gereksinimlerini sıkılaştırdı
- Scan response Android 15'i bozuyor, kapalı bırakmak gerekiyor
- Bonding açık olmazsa Bluetooth kapanıp açılınca yeniden eşleştirmek gerekiyor
- Samsung'un Bluetooth cache'i firmware değişikliklerinde birikim yapıyor, ağ sıfırlama çözüyor

---

## Fotoğraflar

Fotoğrafların büyük hâlini görmek için küçük resimlere tıklayabilirsin.

<p><a href="./2026-04-16%2005-41-55.JPEG" target="_blank"><img src="./2026-04-16%2005-41-55.JPEG" alt="Bluetooth medya kontrolcüsü fotoğrafı 1" width="260" /></a> <a href="./2026-04-16%2005-42-02.JPEG" target="_blank"><img src="./2026-04-16%2005-42-02.JPEG" alt="Bluetooth medya kontrolcüsü fotoğrafı 2" width="260" /></a> <a href="./2026-04-16%2015-20-45.JPEG" target="_blank"><img src="./2026-04-16%2015-20-45.JPEG" alt="Bluetooth medya kontrolcüsü fotoğrafı 3" width="260" /></a> <a href="./2026-04-16%2015-23-14.JPEG" target="_blank"><img src="./2026-04-16%2015-23-14.JPEG" alt="Bluetooth medya kontrolcüsü fotoğrafı 4" width="260" /></a> <a href="./2026-04-16%2015-23-23.JPEG" target="_blank"><img src="./2026-04-16%2015-23-23.JPEG" alt="Bluetooth medya kontrolcüsü fotoğrafı 5" width="260" /></a> <a href="./2026-04-16%2015-23-35.JPEG" target="_blank"><img src="./2026-04-16%2015-23-35.JPEG" alt="Bluetooth medya kontrolcüsü fotoğrafı 6" width="260" /></a></p>
