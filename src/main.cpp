/*
 * ESP32-C3 Super Mini ile BLE Medya Kontrolcüsü
 * Yazar: Adem
 *
 * Windows, Android (Samsung One UI 8 dahil), iOS ve macOS ile çalışıyor.
 * NimBLE 2.5.0 — ESP32-C3'te desteklenen tek BLE yığını.
 *
 * Önemli notlar:
 * - enableScanResponse(true) — TV ve bazı Android cihazlar cihaz adını scan response'tan okur
 * - Tek bağlantı modu — ilk cihaz bağlandıktan sonra advertising durur
 * - Bonding açık — Bluetooth kapanıp açılınca otomatik yeniden bağlanıyor
 * - 2dk bağlantı olmazsa pseudo-sleep, butona basınca uyanıyor
 *
 * Pin değişikliği: GPIO 8 ESP32-C3 Super Mini dahili RGB LED (WS2812)
 * Önceki buton GPIO 8'den GPIO 10'a taşındı (RGB ile çakışıyordu)
 */

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "esp_sleep.h"

// ── Pin tanımları ─────────────────────────────────────────────────────────────
#define PIN_ENC_CLK  4
#define PIN_ENC_DT   5
#define PIN_ENC_SW   6   // Encoder butonu — Play/Pause
#define PIN_NEXT     7   // Sonraki parça
#define PIN_RGB      8   // ESP32-C3 Super Mini dahili LED — aktif LOW
#define PIN_STOP     9   // Durdur
#define PIN_PREV     10  // Önceki parça

#define DEBOUNCE_MS    50
#define RESET_HOLD_MS  2000
#define SLEEP_TIMEOUT  (2UL * 60UL * 1000UL)

// ── Consumer Control tuş bitleri ──────────────────────────────────────────────
#define BIT_NEXT      0x01
#define BIT_PREV      0x02
#define BIT_STOP      0x04
#define BIT_PLAYPAUSE 0x08
#define BIT_VOLUP     0x10
#define BIT_VOLDOWN   0x20

// ── LED yardımcıları (GPIO8 aktif-LOW) ────────────────────────────────────────
static inline void ledOn()  { digitalWrite(PIN_RGB, LOW);  }
static inline void ledOff() { digitalWrite(PIN_RGB, HIGH); }

// ── HID Report Descriptor ─────────────────────────────────────────────────────
// Consumer Control — Report ID 1 — 1 byte (6 bit tuş + 2 bit dolgu)
static const uint8_t hidMap[] = {
    0x05, 0x0C,  // Usage Page: Consumer Devices
    0x09, 0x01,  // Usage: Consumer Control
    0xA1, 0x01,  // Collection: Application
    0x85, 0x01,  //   Report ID: 1
    0x15, 0x00,  //   Logical Min: 0
    0x25, 0x01,  //   Logical Max: 1
    0x75, 0x01,  //   Report Size: 1 bit
    0x95, 0x06,  //   Report Count: 6
    0x09, 0xB5,  //   Sonraki parça
    0x09, 0xB6,  //   Önceki parça
    0x09, 0xB7,  //   Durdur
    0x09, 0xCD,  //   Play/Pause
    0x09, 0xE9,  //   Ses artır
    0x09, 0xEA,  //   Ses azalt
    0x81, 0x02,  //   Input (Data, Variable, Absolute)
    0x75, 0x02,  //   Report Size: 2 bit (dolgu) — önce Size, sonra Count
    0x95, 0x01,  //   Report Count: 1
    0x81, 0x03,  //   Input (Constant)
    0xC0         // End Collection
};

// ── BLE nesneleri ─────────────────────────────────────────────────────────────
static NimBLEHIDDevice      *hid          = nullptr;
static NimBLECharacteristic *pInput       = nullptr;
static NimBLEServer         *pServer      = nullptr;

// volatile: BLE callback'leri ayrı FreeRTOS task'ında çalışır
static volatile int      connCount    = 0;
static volatile bool     connected    = false;
static volatile uint16_t activeHandle = BLE_HS_CONN_HANDLE_NONE;

// ── Uyku zamanlayıcısı ────────────────────────────────────────────────────────
static unsigned long disconnectTime = 0;
static bool          sleepTimerOn   = false;

static void goToSleep() {
    Serial.println("[SYS] Bekleme modu — uyandirmak icin bir butona bas.");
    Serial.flush();
    ledOff();
    NimBLEDevice::stopAdvertising();

    const uint8_t wakePins[] = {PIN_ENC_SW, PIN_NEXT, PIN_STOP, PIN_PREV};
    while (true) {
        for (uint8_t p : wakePins) {
            if (digitalRead(p) == LOW) {
                delay(30);
                if (digitalRead(p) == LOW) {
                    Serial.println("[SYS] Uyandim!");
                    sleepTimerOn   = false;
                    disconnectTime = millis();
                    NimBLEDevice::startAdvertising();
                    while (digitalRead(p) == LOW) delay(10);
                    return;
                }
            }
        }
        delay(20);
    }
}

// ── BLE Server callback'leri ──────────────────────────────────────────────────
class ServerCB : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *pSvr, NimBLEConnInfo &connInfo) override {
        connCount++;
        connected     = true;
        sleepTimerOn  = false;
        activeHandle  = connInfo.getConnHandle();
        Serial.printf("[BLE] Baglandi: %s\n", connInfo.getAddress().toString().c_str());
        // Tek cihaz modu — bağlandıktan sonra advertising durdur
        NimBLEDevice::stopAdvertising();
    }

    void onDisconnect(NimBLEServer *pSvr, NimBLEConnInfo &connInfo,
                      int reason) override {
        if (connCount > 0) connCount--;
        if (connCount == 0) {
            connected      = false;
            disconnectTime = millis();
            sleepTimerOn   = true;
            Serial.println("[BLE] Kesti — yeniden yayinlaniyor");
            NimBLEDevice::startAdvertising();
        }
    }

    void onAuthenticationComplete(NimBLEConnInfo &connInfo) override {
        Serial.printf("[SEC] enc=%d bonded=%d\n",
                      connInfo.isEncrypted(), connInfo.isBonded());
    }
};

// ── Encoder ISR — 4-durum state machine ───────────────────────────────────────
static const int8_t ENC_TABLE[16] = {
     0,  1, -1,  0,
    -1,  0,  0,  1,
     1,  0,  0, -1,
     0, -1,  1,  0
};
volatile int   encDelta     = 0;
static uint8_t encPrevState = 0;
static int8_t  encAccum     = 0;

void IRAM_ATTR encISR() {
    uint8_t cur = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
    encAccum += ENC_TABLE[(encPrevState << 2) | cur];
    encPrevState = cur;
    if      (encAccum >=  4) { encDelta++;  encAccum = 0; }
    else if (encAccum <= -4) { encDelta--;  encAccum = 0; }
}

// ── Tuş kuyruğu ───────────────────────────────────────────────────────────────
#define QUEUE_SIZE 16
static uint8_t          keyQueue[QUEUE_SIZE];
static volatile uint8_t qHead = 0, qTail = 0;

static void enqueueKey(uint8_t bit) {
    uint8_t next = (qTail + 1) % QUEUE_SIZE;
    if (next != qHead) { keyQueue[qTail] = bit; qTail = next; }
}

static void processKeyQueue() {
    if (!connected || !pInput) return;
    static uint8_t       sendState = 0;
    static unsigned long sendAt    = 0;
    unsigned long now = millis();
    if (sendState == 1) {
        if (now - sendAt >= 25) {
            uint8_t z[1] = {0};
            pInput->setValue(z, 1); pInput->notify();
            sendState = 0; sendAt = now;
        }
        return;
    }
    if (qHead != qTail && now - sendAt >= 10) {
        uint8_t buf[1] = {keyQueue[qHead]};
        qHead = (qHead + 1) % QUEUE_SIZE;
        pInput->setValue(buf, 1); pInput->notify();
        sendState = 1; sendAt = now;
    }
}

// ── Buton debounce ────────────────────────────────────────────────────────────
struct Btn { uint8_t pin; bool last, sent; unsigned long t; };
static Btn bSW   = {PIN_ENC_SW, HIGH, true, 0};
static Btn bNext = {PIN_NEXT,   HIGH, true, 0};
static Btn bPrev = {PIN_PREV,   HIGH, true, 0};
static Btn bStop = {PIN_STOP,   HIGH, true, 0};

static void handleBtn(Btn &b, uint8_t bit) {
    unsigned long now = millis();
    bool cur = digitalRead(b.pin);
    if (cur != b.last) { b.t = now; b.last = cur; b.sent = false; }
    if (!b.sent && (now - b.t >= DEBOUNCE_MS) && cur == LOW) {
        enqueueKey(bit); b.sent = true;
    }
}

// ── LED durum göstergesi ──────────────────────────────────────────────────────
static unsigned long ledTimer = 0;
static bool          ledPhase = false;

static void updateLED() {
    if (connected) { ledOn(); return; }
    unsigned long now = millis();
    if (now - ledTimer >= 400) {
        ledPhase = !ledPhase;
        ledPhase ? ledOn() : ledOff();
        ledTimer = now;
    }
}

// ── Next+Prev 2sn basılı = tüm eşleştirmeleri sil ────────────────────────────
static unsigned long resetStart = 0;
static bool          resetArmed = false;

static void checkPairingReset() {
    bool n = (digitalRead(PIN_NEXT) == LOW);
    bool p = (digitalRead(PIN_PREV) == LOW);
    if (n && p) {
        if (!resetArmed) { resetArmed = true; resetStart = millis(); }
        else if (millis() - resetStart >= RESET_HOLD_MS) {
            Serial.println("[RST] Bond'lar siliniyor...");
            // Aktif bağlantıyı kapat
            if (activeHandle != BLE_HS_CONN_HANDLE_NONE) {
                pServer->disconnect(activeHandle);
                activeHandle = BLE_HS_CONN_HANDLE_NONE;
            }
            NimBLEDevice::deleteAllBonds();
            connected    = false;
            connCount    = 0;
            resetArmed   = false;
            sleepTimerOn = false;
            // LED ile bildir: 3 hızlı yanıp sönme
            for (int i = 0; i < 6; i++) {
                i % 2 == 0 ? ledOn() : ledOff();
                delay(100);
            }
            ledOff();
            NimBLEDevice::startAdvertising();
            Serial.println("[RST] Sifirlandi");
            while (digitalRead(PIN_NEXT) == LOW || digitalRead(PIN_PREV) == LOW)
                delay(10);
            bNext.last = HIGH; bNext.sent = true;
            bPrev.last = HIGH; bPrev.sent = true;
        }
    } else {
        resetArmed = false;
    }
}

// ── setup ─────────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);

    pinMode(PIN_ENC_CLK, INPUT_PULLUP);
    pinMode(PIN_ENC_DT,  INPUT_PULLUP);
    pinMode(PIN_ENC_SW,  INPUT_PULLUP);
    pinMode(PIN_NEXT,    INPUT_PULLUP);
    pinMode(PIN_STOP,    INPUT_PULLUP);
    pinMode(PIN_PREV,    INPUT_PULLUP);
    pinMode(PIN_RGB,     OUTPUT);
    ledOff();

    // Açılış animasyonu
    for (int i = 0; i < 4; i++) { ledOn(); delay(100); ledOff(); delay(100); }

    Serial.println("\n[SYS] MediaCtrl baslatiliyor...");

    encPrevState = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_CLK), encISR, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_DT),  encISR, CHANGE);

    // NimBLE
    NimBLEDevice::init("MediaCtrl");
    NimBLEDevice::setPower(9);

    // Just Works bonding — PIN istenmez, SC=false (geniş uyumluluk)
    NimBLEDevice::setSecurityAuth(true, false, false);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

    // GATT Server
    pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(new ServerCB());

    // HID Device
    hid = new NimBLEHIDDevice(pServer);
    hid->setManufacturer("Generic");
    hid->setPnp(0x01, 0x02E5, 0xABCD, 0x0110);
    hid->setHidInfo(0x00, 0x01);
    hid->setReportMap((uint8_t*)hidMap, sizeof(hidMap));
    pInput = hid->getInputReport(1);
    hid->setBatteryLevel(100);
    pServer->start();

    // Advertising
    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(0x0400);    // Generic Remote Control
    adv->addServiceUUID("1812");   // HID Service
    adv->enableScanResponse(true); // Cihaz adı scan response'ta
    adv->setMinInterval(32);       // 20ms
    adv->setMaxInterval(160);      // 100ms
    adv->start();

    Serial.println("[BLE] MediaCtrl yayinda");

    disconnectTime = millis();
    sleepTimerOn   = true;
}

// ── loop ──────────────────────────────────────────────────────────────────────
void loop() {
    updateLED();
    checkPairingReset();

    if (sleepTimerOn && !connected) {
        if (millis() - disconnectTime >= SLEEP_TIMEOUT) {
            goToSleep();
        }
    }

    if (!connected) return;

    // Encoder → ses
    if (encDelta) {
        noInterrupts();
        int d = encDelta; encDelta = 0;
        interrupts();
        uint8_t key = (d > 0) ? BIT_VOLUP : BIT_VOLDOWN;
        for (int i = 0; i < abs(d); i++) enqueueKey(key);
    }

    // Butonlar (Next+Prev aynı anda basılıysa reset modu, tuş gönderme)
    bool nDown = (digitalRead(PIN_NEXT) == LOW);
    bool pDown = (digitalRead(PIN_PREV) == LOW);
    handleBtn(bSW,   BIT_PLAYPAUSE);
    handleBtn(bStop, BIT_STOP);
    if (!(nDown && pDown)) {
        handleBtn(bNext, BIT_NEXT);
        handleBtn(bPrev, BIT_PREV);
    }

    processKeyQueue();
}