/**
 * @file main.cpp
 * @brief A HGA22-vevő mintavételezése, dekódolása és kijelzése Arduino Nanón, Nokia 5110 kijelzőn.
 *
 * A vételi és időzítési értékek kísérleti beállítások; a tényleges vételt és
 * az időbélyeg érvényességi időpontját a megépített vevővel kell ellenőrizni.
 */
#include <Adafruit_GFX.h>
#include <Adafruit_PCD8544.h>
#include <Arduino.h>
#include <Fonts/Picopixel.h>
#include <util/atomic.h>

#include "HgaReceiver.h"

// Debug mód: a soros kimenetre írja a hibákat és információkat.
#define __DEBUG__

/** @brief Nokia 5110 kijelző hardveres SPI-n: D13 SCLK, D11 DIN, D6 DC, D7 CE, D5 RST.
 * Néhány kijelző 3,3 V-os illesztést igényel!!
 */
Adafruit_PCD8544 lcd(6, 7, 5);

/**
 * @brief Az időtáviratok ellenőrző- és dekódolóállapota.
 */
HgaFrameParser parser;

/** @brief A frekvenciadöntésekből soros bájtokat előállító dekóder. */
HgaSerialDecoder serialDecoder;

/** @brief Fordított bitpolaritású soros dekóder. */
HgaSerialDecoder invertedSerialDecoder;

/** @brief A fordított polaritással dekódolt időtáviratok ellenőrzője. */
HgaFrameParser invertedParser;

/** @brief Kísérleti fordított dekóder, amely 1,5-szeres felső FSK-energiával dönt. */
HgaSerialDecoder compensatedSerialDecoder;

/** @brief A kompenzált dekóder időtáviratainak ellenőrzője. */
HgaFrameParser compensatedParser;

/** @brief A kompenzált jel korábbi bitközéppel dolgozó dekódere. */
HgaSerialDecoder earlySerialDecoder(true);

/** @brief A korábbi bitmintavételezés időtáviratainak ellenőrzője. */
HgaFrameParser earlyParser;

/** @brief A két középfrekvenciás összetevő energiáját mérő detektor. */
HgaGoertzel goertzel;

/** @brief A nyugalmi vivő keskenysávú jelenlétét vizsgáló detektor. */
HgaCarrierDetector carrierDetector;

/**
 * @brief Az ADC-megszakítás és a főciklus közötti 256 elemű körpuffer.
 *
 * Egy hely üresen marad, hogy a tele és az üres állapot megkülönböztethető
 * legyen. Az írási és olvasási index 8 bites, ezért automatikusan körbefordul.
 */
volatile uint8_t adcQueue[256];
volatile uint8_t adcWrite = 0;
volatile uint8_t adcRead = 0;
volatile bool adcOverflow = false;

/**
 * @brief 8 kHz-es időzítő-megszakítás: új ADC-konverziót indít.
 *
 * Ha az előző konverzió még tart, a minta kimaradását túlcsordulásként jelzi.
 */
ISR(TIMER2_COMPA_vect) {

    // Ellenőrizzük, hogy az előző ADC-konverzió befejeződött-e
    if (ADCSRA & _BV(ADSC)) { // Az előző konverzió még tart
        adcOverflow = true;
    } else {
        ADCSRA |= _BV(ADSC); // Új konverzió indítása
    }
}

/**
 * @brief Az elkészült ADC-minta felső 8 bitjét a körpufferbe helyezi.
 *
 * A megtelt pufferbe nem ír; a hibát a főciklusnak jelzi.
 */
ISR(ADC_vect) {
    uint8_t next = adcWrite + 1;
    uint8_t sample = ADCH;
    if (next == adcRead) {
        adcOverflow = true;
    } else {
        adcQueue[adcWrite] = sample;
        adcWrite = next;
    }
}

/**
 * @brief Elindítja a helyi oszcillátort és a középfrekvencia mintavételezését.
 *
 * A Timer1 a D9/OC1A lábon névleg 133 333,33 Hz-es négyszögjelet ad ki.
 * A Timer2 8 kHz-enként indítja az A0 bemenet ADC-konverzióját.
 */
static void startSampling() {

    pinMode(9, OUTPUT);              // D9 kimenet a helyi oszcillátorhoz
    TCCR1B = 0;                      // Timer1 leállítása és konfigurálás előkészítése
    TCCR1A = _BV(COM1A0);            //  OC1A átkapcsolása összehasonlításkor
    OCR1A = 59;                      // 133 333,33 Hz-hez szükséges érték
    TCNT1 = 0;                       // Timer1 számláló nullázása
    TCCR1B = _BV(WGM12) | _BV(CS10); // CTC mód, prescaler = 1

    ADMUX = _BV(REFS0) | _BV(ADLAR);                          // AVcc referencia, balra igazított eredmény
    ADCSRA = _BV(ADEN) | _BV(ADIE) | _BV(ADPS2) | _BV(ADPS1); // ADC engedélyezése, megszakítás engedélyezése, prescaler = 64
    DIDR0 |= _BV(ADC0D);                                      // Digitális bemenet letiltása az ADC0 lábon
    TCCR2A = _BV(WGM21);                                      // CTC mód Timer2
    TCCR2B = _BV(CS21);                                       // Prescaler = 8
    OCR2A = 249;                                              // 8 kHz-es megszakítás
    TCNT2 = 0;                                                // Timer2 számláló nullázása
    TIMSK2 = _BV(OCIE2A);                                     // Timer2 összehasonlító megszakítás engedélyezése
}

/** @brief Az utolsó küszöb feletti KF-energia időpontja a millis() szerint. */
static uint32_t lastSignalMs = 0;

/** @brief Az utolsó érvényes időtávirat feldolgozásának időpontja. */
static uint32_t lastFrameMs = 0;

/** @brief A kijelzett másodperc kezdete a millis() időalapján. */
static uint32_t clockBaseMs = 0;

/** @brief Az utolsó szinkronizálás óta továbbjáratott helyi idő. */
static HgaTime clockTime = {};

/** @brief Igaz, ha már érkezett érvényes időtávirat. */
static bool haveTime = false;

/** @brief Van még érvényes vagy rövid ideig megtartott frekvenciadöntés. */
static bool signalPresent = false;

/** @brief Egymás utáni gyenge ablakok száma az utolsó döntés óta. */
static uint8_t weakRun = 0;

/** @brief Kísérleti vivőjelzés, a dekóder döntésétől függetlenül. */
static bool receptionPresent = false;

/** @brief A vételjelzés számításának 10 ms-os ütemezője. */
static uint8_t carrierTick = 0;

/** @brief Túlcsordulás után a következő érvényes időtáviratig hamis. */
static bool streamHealthy = true;
static bool lastDecision = false;
static bool lastCompensatedDecision = false;
static float vccVolts = 0.0f;
static bool vccValid = false;
static bool vccMeasured = false;
static uint32_t lastVccMeasurementMs = 0;

/**
 * @brief A dekóder kísérleti minimális Goertzel-energiája.
 * Az értéke egy áthangolt DCF77 antennához illesztve
 */
static constexpr int32_t decoderEnergyThreshold = 100;

#ifdef __DEBUG__
/** @brief Egy mérési időszak vételi és dekódolási adatai. */
struct Diagnostics {
    uint32_t durationMs;
    int32_t lowMax;
    int32_t highMax;
    uint32_t acMax;
    uint16_t lowDecisions;
    uint16_t highDecisions;
    uint16_t weakWindows;
    uint16_t clippedSamples;
    uint16_t normalBytes;
    uint16_t invertedBytes;
    uint16_t compensatedBytes;
    uint16_t earlyBytes;
    uint16_t overflows;
    uint16_t frames;
    uint8_t adcMin;
    uint8_t adcMax;
    bool carrier;
};

/** @brief Az indulás óta dekóderenként elfogadott időtáviratok száma. */
struct FrameCounts {
    uint32_t normal;
    uint32_t inverted;
    uint32_t compensated;
    uint32_t early;
};

static Diagnostics diagnostics = {};
static Diagnostics diagnosticsReport = {};
static FrameCounts frameCounts = {};
static FrameCounts frameCountsReport = {};
static uint32_t diagnosticsStartMs = 0;
static uint8_t diagnosticsLine = 0;
#endif

/**
 * @brief Érvényes időtáviratból beállítja a helyi órát.
 * @param received Az ellenőrzött táviratból kiolvasott idő.
 * @param now A feldolgozás időpontja a millis() szerint.
 */
static void acceptTime(const HgaTime &received, uint32_t now) {
    clockTime = received;
    clockBaseMs = now - received.millisecond;
    lastFrameMs = now;
    haveTime = true;
    streamHealthy = true;
#ifdef __DEBUG__
    ++diagnostics.frames;
#endif
}

/**
 * @brief Egy Goertzel-ablak energiáiból frissíti a vételjelzést és a dekódert.
 *
 * @param low Az alsó keresési frekvencia relatív energiája.
 * @param high A felső keresési frekvencia relatív energiája.
 * @param now A millis() aktuális értéke, ezredmásodpercben.
 */
static void processEnergy(int32_t low, int32_t high, uint32_t now) {
    int32_t level = low > high ? low : high;

#ifdef __DEBUG__
    if (low > diagnostics.lowMax)
        diagnostics.lowMax = low;
    if (high > diagnostics.highMax)
        diagnostics.highMax = high;
    if (level < decoderEnergyThreshold)
        ++diagnostics.weakWindows;
    else if (high > low)
        ++diagnostics.highDecisions;
    else
        ++diagnostics.lowDecisions;
#endif

    bool highDecision, compensatedDecision;

    // Ha a jel szintje a küszöb alatt van, gyenge ablaknak tekintjük.
    if (level < decoderEnergyThreshold) {
        if (!signalPresent) {
            return;
        }
        if (++weakRun > 2) {
            serialDecoder.reset();
            parser.reset();
            invertedSerialDecoder.reset();
            invertedParser.reset();
            compensatedSerialDecoder.reset();
            compensatedParser.reset();
            earlySerialDecoder.reset();
            earlyParser.reset();
            signalPresent = false;
            return;
        }
        highDecision = lastDecision;
        compensatedDecision = lastCompensatedDecision;

    } else {
        // Ha a jel szintje a küszöb felett van, frissítjük a vételjelzést és a dekódert.
        weakRun = 0;
        signalPresent = true;
        lastSignalMs = now;
        highDecision = high > low;
        lastDecision = highDecision;
        compensatedDecision = high > low - low / 3;
        lastCompensatedDecision = compensatedDecision;
    }

    uint8_t byteValue;
    // Normál dekóder feldolgozása
    if (serialDecoder.push(highDecision, byteValue)) {
#ifdef __DEBUG__
        ++diagnostics.normalBytes;
#endif
        HgaTime received;
        if (parser.push(byteValue, received, now)) {
#ifdef __DEBUG__
            ++frameCounts.normal;
#endif
            acceptTime(received, now);
        }
    }
    if (invertedSerialDecoder.push(!highDecision, byteValue)) {
#ifdef __DEBUG__
        ++diagnostics.invertedBytes;
#endif
        HgaTime received;
        if (invertedParser.push(byteValue, received, now)) {
#ifdef __DEBUG__
            ++frameCounts.inverted;
#endif
            acceptTime(received, now);
        }
    }

    // Kompenzált dekóder feldolgozása
    if (compensatedSerialDecoder.push(!compensatedDecision, byteValue)) {
#ifdef __DEBUG__
        ++diagnostics.compensatedBytes;
#endif
        HgaTime received;
        if (compensatedParser.push(byteValue, received, now)) {
#ifdef __DEBUG__
            ++frameCounts.compensated;
#endif
            acceptTime(received, now);
        }
    }
    if (earlySerialDecoder.push(!compensatedDecision, byteValue)) {
#ifdef __DEBUG__
        ++diagnostics.earlyBytes;
#endif
        HgaTime received;
        if (earlyParser.push(byteValue, received, now)) {
#ifdef __DEBUG__
            ++frameCounts.early;
#endif
            acceptTime(received, now);
        }
    }
}

/**
 * @brief Egy ADC-mintából frissíti a vételi állapotot és az idődekódert.
 *
 * A 135 430/135 770 Hz-es bemeneti frekvenciákból a 133 333,33 Hz-es
 * keverőjellel névleg 2096,67/2436,67 Hz lesz. A detektor a korábban mért
 * 1900 Hz-es csúcsra és az ebből számított 2240 Hz-re van állítva.
 * A dekóder energiaküszöbe alatt legfeljebb két ablakig megtartja az utolsó döntést.
 * A vételjelzés a két frekvencia energiáját az ablak teljes energiájához
 * viszonyítja; nem azonosítja biztosan az adót.
 *
 * @param sample Az ADC balra igazított eredményének felső 8 bitje.
 */
static void processSample(uint8_t sample) {
#ifdef __DEBUG__
    if (sample < diagnostics.adcMin)
        diagnostics.adcMin = sample;
    if (sample > diagnostics.adcMax)
        diagnostics.adcMax = sample;
    if (sample == 0 || sample == 255)
        ++diagnostics.clippedSamples;
#endif
    int32_t low, high;
    if (!goertzel.push(sample, low, high))
        return;
    uint32_t now = millis();
    if (++carrierTick == 8) {
        carrierTick = 0;
        uint32_t acEnergy;
        if (goertzel.acEnergy(acEnergy)) {
            receptionPresent = carrierDetector.push(low, high, acEnergy);
#ifdef __DEBUG__
            if (acEnergy > diagnostics.acMax)
                diagnostics.acMax = acEnergy;
#endif
        }
    }
    processEnergy(low, high, now);
}

/**
 * @brief A mintavételi kihagyás után eldobja a hiányos jelfolyamot.
 * @param invalidateSynchronization Igaz, ha a kihagyás érvényteleníti a szinkront.
 */
static void resetReceiverState(bool invalidateSynchronization = true) {
    goertzel.reset();
    signalPresent = false;
    weakRun = 0;
    carrierDetector.reset();
    carrierTick = 0;
    receptionPresent = false;
    if (invalidateSynchronization) {
        streamHealthy = false;
    }
    serialDecoder.reset();
    parser.reset();
    invertedSerialDecoder.reset();
    invertedParser.reset();
    compensatedSerialDecoder.reset();
    compensatedParser.reset();
    earlySerialDecoder.reset();
    earlyParser.reset();
}

/**
 * @brief Feldolgozza a várakozó ADC-mintákat és kezeli a mintavesztést.
 */
static void serviceSamples() {
    if (adcOverflow) {
#ifdef __DEBUG__
        ++diagnostics.overflows;
#endif
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            adcRead = adcWrite;
            adcOverflow = false;
        }
        resetReceiverState();
    }
    uint8_t pendingEnd = adcWrite;
    while (adcRead != pendingEnd) {
        uint8_t sample = adcQueue[adcRead];
        ++adcRead;
        processSample(sample);
    }
}

#ifdef __DEBUG__
/**
 * @brief A soros diagnosztikát kezeli a mintavétel blokkolása nélkül.
 *
 * Egy sor csak akkor kerül az adópufferbe, ha a teljes sor biztosan elfér benne.
 */
static void serviceDiagnostics(uint32_t now) {

    // Másodpercenként rissíti a diagnosztikai adatokat.
    if (diagnosticsLine == 0 && static_cast<uint32_t>(now - diagnosticsStartMs) >= 1000UL) {
        diagnostics.durationMs = now - diagnosticsStartMs;
        diagnostics.carrier = receptionPresent;
        diagnosticsReport = diagnostics;
        frameCountsReport = frameCounts;
        diagnostics = {};
        diagnostics.adcMin = 255;
        diagnosticsStartMs = now;
        diagnosticsLine = 1;
    }
    if (diagnosticsLine == 0 || Serial.availableForWrite() < 63)
        return;

    switch (diagnosticsLine++) {
        case 1:
            Serial.print(F("Mérés: ms="));
            Serial.print(diagnosticsReport.durationMs);
            Serial.print(F(" vivő="));
            Serial.print(diagnosticsReport.carrier);
            Serial.print(F(" AC-csúcs="));
            Serial.println(diagnosticsReport.acMax);
            break;
        case 2:
            Serial.print(F("ADC: min="));
            Serial.print(diagnosticsReport.adcMin);
            Serial.print(F(" max="));
            Serial.print(diagnosticsReport.adcMax);
            Serial.print(F(" szélső="));
            Serial.println(diagnosticsReport.clippedSamples);
            break;
        case 3:
            Serial.print(F("FSK-csúcs: alsó="));
            Serial.print(diagnosticsReport.lowMax);
            Serial.print(F(" felső="));
            Serial.println(diagnosticsReport.highMax);
            break;
        case 4:
            Serial.print(F("Ablak: alsó="));
            Serial.print(diagnosticsReport.lowDecisions);
            Serial.print(F(" felső="));
            Serial.print(diagnosticsReport.highDecisions);
            Serial.print(F(" gyenge="));
            Serial.println(diagnosticsReport.weakWindows);
            break;
        case 5:
            Serial.print(F("Bájt: normál="));
            Serial.print(diagnosticsReport.normalBytes);
            Serial.print(F(" ford.="));
            Serial.print(diagnosticsReport.invertedBytes);
            Serial.print(F(" komp.="));
            Serial.print(diagnosticsReport.compensatedBytes);
            Serial.print(F(" korai="));
            Serial.println(diagnosticsReport.earlyBytes);
            break;
        case 6:
            Serial.print(F("Túlcsordulás="));
            Serial.print(diagnosticsReport.overflows);
            Serial.print(F(" időtávirat="));
            Serial.println(diagnosticsReport.frames);
            break;
        case 7:
            Serial.print(F("Idő össz.: normál="));
            Serial.print(frameCountsReport.normal);
            Serial.print(F(" ford.="));
            Serial.println(frameCountsReport.inverted);
            break;
        case 8:
            Serial.print(F("Idő össz.: komp.="));
            Serial.print(frameCountsReport.compensated);
            Serial.print(F(" korai="));
            Serial.println(frameCountsReport.early);
            diagnosticsLine = 0;
            break;
    }
}
#endif

/**
 * @brief Blokkoló ADC-konverziót végez, amikor az ADC-megszakítás le van tiltva.
 */
static uint16_t readAdcConversion() {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {
    }
    return ADC;
}

/**
 * @brief Megméri az AVcc tápfeszültséget, majd visszaállítja a 8 kHz-es mintavételt.
 *
 * A tervezett szünet eldobja a hiányos táviratot, de nem törli az előző szinkront.
 *
 * @param[out] volts A mért tápfeszültség voltban.
 * @return Hamis, ha az ADC nem adott érvényes eredményt.
 */
static bool readVccInVolts(float &volts) {
    const uint8_t savedAdmux = ADMUX;
    const uint8_t savedAdcsra = ADCSRA & static_cast<uint8_t>(~(_BV(ADSC) | _BV(ADIF)));
    const uint8_t savedTimer2Control = TCCR2B;
    const uint8_t savedTimer2Mask = TIMSK2;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        TIMSK2 &= static_cast<uint8_t>(~_BV(OCIE2A));
        TCCR2B = 0;
        TIFR2 = _BV(OCF2A);
    }

    while (ADCSRA & _BV(ADSC)) {
    }
    ADCSRA &= static_cast<uint8_t>(~_BV(ADIE));
    ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1);
    delay(2);

    static_cast<void>(readAdcConversion());
    uint16_t result = readAdcConversion();

    ADMUX = savedAdmux;
    static_cast<void>(readAdcConversion());
    static_cast<void>(readAdcConversion());
    ADCSRA = savedAdcsra | _BV(ADIF);

    // Mintavételezés feldolgozása a Vcc mérés után
    serviceSamples();
    resetReceiverState(false);

    TCNT2 = 0;
    TIFR2 = _BV(OCF2A);
    TCCR2B = savedTimer2Control;
    TIMSK2 = savedTimer2Mask;

    if (result == 0)
        return false;
    volts = (1126400.0f / static_cast<float>(result)) / 1000.0f;
    return true;
}

/**
 * @brief A Nano időalapja szerint továbbjáratja a már beállított órát.
 *
 * Vételkieséskor is működik, de a pontossága a Nano órajelétől függ.
 *
 * @param now A millis() aktuális értéke, ezredmásodpercben.
 */
static void advanceClock(uint32_t now) {
    while (haveTime && static_cast<uint32_t>(now - clockBaseMs) >= 1000) {
        clockBaseMs += 1000;
        hgaAdvanceSecond(clockTime);
    }
}

/**
 * @brief Kirajzolja a státuszsávot a kijelzőn.
 *
 * @param carrierPresent Igaz, ha vivő érzékelhető.
 * @param synced Igaz, ha a szinkronizáció jelen van.
 * @param updateCarrier Újra kell rajzolni a vivőjelzést.
 * @param updateSync Újra kell rajzolni a szinkronjelzést.
 * @param updateVoltage Újra kell rajzolni a tápfeszültséget.
 * @param drawSeparators Ki kell rajzolni az elválasztókat.
 */
static void drawStatusBar(bool carrierPresent, bool synced, bool updateCarrier, bool updateSync, bool updateVoltage, bool drawSeparators) {
    lcd.setTextSize(1);
    lcd.setFont(&Picopixel);

    if (updateCarrier) {
        lcd.fillRect(0, 0, 28, 7, carrierPresent ? BLACK : WHITE);
        lcd.setTextColor(carrierPresent ? WHITE : BLACK);
        lcd.setCursor(1, 4);
        lcd.print(F("Carrier"));
        // Mintavételezés feldolgozása a vivőjelzés rajzolása után
        serviceSamples();
    }
    if (updateSync) {
        lcd.fillRect(32, 0, 18, 7, synced ? BLACK : WHITE);
        lcd.setTextColor(synced ? WHITE : BLACK);
        lcd.setCursor(33, 4);
        lcd.print(F("Sync"));
        // Mintavételezés feldolgozása a szinkronjelzés rajzolása után
        serviceSamples();
    }
    if (updateVoltage) {
        lcd.fillRect(55, 0, 29, 7, WHITE);
        lcd.setTextColor(BLACK);
        lcd.setCursor(55, 4);
        if (vccValid) {
            lcd.print(vccVolts, 2);
            lcd.print('V');
        } else {
            lcd.print(F("ERR"));
        }
        // Mintavételezés feldolgozása a tápfeszültség rajzolása után
        serviceSamples();
    }

    if (drawSeparators) {
        lcd.drawFastVLine(30, 0, 7, BLACK);
        lcd.drawFastVLine(52, 0, 7, BLACK);
    }
    lcd.setFont();
    lcd.display();
}

/**
 * @brief Kirajzolja az időt a kijelzőn.
 *
 * @param time Az aktuális idő.
 * @param valid Igaz, ha az idő érvényes.
 * @param updateHoursMinutes Újra kell rajzolni az órát és a percet.
 * @param updateSeparator Ki kell rajzolni a másodperc előtti kettőspontot.
 * @param updateTens Újra kell rajzolni a másodperc tízes számjegyét.
 * @param updateOnes Újra kell rajzolni a másodperc egyes számjegyét.
 */
static void drawTime(const HgaTime &time, bool valid, bool updateHoursMinutes, bool updateSeparator, bool updateTens, bool updateOnes) {
    lcd.setFont();

    // Óra és perc frissítése a kijelzőn
    if (updateHoursMinutes) {
        lcd.setTextSize(2);
        lcd.setTextColor(BLACK, WHITE);
        lcd.setCursor(0, 18);
        char digits[] = "--:--";
        if (valid) {
            digits[0] = '0' + time.hour / 10;
            digits[1] = '0' + time.hour % 10;
            digits[3] = '0' + time.minute / 10;
            digits[4] = '0' + time.minute % 10;
        }

        // Mintavételezés feldolgozása az óra és perc rajzolása után
        for (uint8_t i = 0; i < 5; ++i) {
            lcd.write(digits[i]);
            serviceSamples();
        }
    }

    // Másodperc frissítése a kijelzőn
    lcd.setTextSize(1);
    lcd.setTextColor(BLACK);

    // Másodperc előtti kettőspont frissítése
    if (updateSeparator) {
        lcd.setCursor(64, 25);
        lcd.print(':');
    }

    // Tizes számjegy frissítése
    if (updateTens) {
        lcd.fillRect(70, 25, 5, 7, WHITE);
        lcd.setCursor(70, 25);
        lcd.print(valid ? static_cast<char>('0' + time.second / 10) : '-');
    }

    // Egyes számjegy frissítése
    if (updateOnes) {
        lcd.fillRect(76, 25, 5, 7, WHITE);
        lcd.setCursor(76, 25);
        lcd.print(valid ? static_cast<char>('0' + time.second % 10) : '-');
    }
    lcd.display();
}

/**
 * @brief Kirajzolja a dátumot a kijelzőn.
 *
 * @param time Az aktuális idő.
 * @param valid Igaz, ha az idő érvényes.
 */
static void drawDate(const HgaTime &time, bool valid) {

    lcd.setTextSize(1);
    lcd.setTextColor(BLACK, WHITE);
    lcd.setCursor(0, 39);

    if (valid) {

        // Év, hónap és nap kirajzolása a kijelzőn
        lcd.print(time.year);
        serviceSamples();

        // Hónap kirajzolása előtt a nullát hozzáadjuk, ha szükséges
        lcd.print('.');
        if (time.month < 10) {
            lcd.print('0');
        }
        lcd.print(time.month);
        serviceSamples();

        // Nap kirajzolása előtt a nullát hozzáadjuk, ha szükséges
        lcd.print('.');
        if (time.day < 10) {
            lcd.print('0');
        }
        lcd.print(time.day);
        serviceSamples();

    } else {

        // Érvénytelen dátum esetén kötőjelekkel jelöljük a helyeket
        for (uint8_t i = 0; i < 10; ++i) {
            lcd.write(i == 4 || i == 7 ? '.' : '-');
            serviceSamples();
        }
    }
    lcd.display();
}

/**
 * @brief Csak a megváltozott státusz-, idő- és dátumterületeket frissíti.
 * @param now A millis() aktuális értéke, ezredmásodpercben.
 */
static void drawDisplay(uint32_t now) {
    HgaTime shownTime = clockTime;
    bool showTime = haveTime;
    bool carrierPresent = receptionPresent;
    bool synced = haveTime && streamHealthy && static_cast<uint32_t>(now - lastFrameMs) < 30000UL && static_cast<uint32_t>(now - lastSignalMs) < 1000UL;
    int16_t voltageHundredths = vccValid ? static_cast<int16_t>(vccVolts * 100.0f + 0.5f) : -1;

    static bool statusInitialized = false;
    static bool previousCarrier = false;
    static bool previousSync = false;
    static int16_t previousVoltageHundredths = -2;
    bool carrierChanged = !statusInitialized || previousCarrier != carrierPresent;
    bool syncChanged = !statusInitialized || previousSync != synced;
    bool voltageChanged = !statusInitialized || previousVoltageHundredths != voltageHundredths;

    // Ha a státusz, szinkron vagy feszültség változott, frissítjük a státuszsávot
    if (carrierChanged || syncChanged || voltageChanged) {
        drawStatusBar(carrierPresent, synced, carrierChanged, syncChanged, voltageChanged, !statusInitialized);
        serviceSamples();
        statusInitialized = true;
        previousCarrier = carrierPresent;
        previousSync = synced;
        previousVoltageHundredths = voltageHundredths;
    }

    static bool timeInitialized = false;
    static bool previousTimeValid = false;
    static HgaTime previousTime = {};
    bool timeValidityChanged = !timeInitialized || previousTimeValid != showTime;
    bool hoursMinutesChanged = timeValidityChanged || (showTime && (previousTime.hour != shownTime.hour || previousTime.minute != shownTime.minute));
    bool secondsTensChanged = timeValidityChanged || (showTime && previousTime.second / 10 != shownTime.second / 10);
    bool secondsOnesChanged = timeValidityChanged || (showTime && previousTime.second % 10 != shownTime.second % 10);

    // Ha az idő változott, frissítjük az időterületet
    if (hoursMinutesChanged || secondsTensChanged || secondsOnesChanged) {
        drawTime(shownTime, showTime, hoursMinutesChanged, !timeInitialized, secondsTensChanged, secondsOnesChanged);
        serviceSamples();
        timeInitialized = true;
        previousTimeValid = showTime;
        previousTime = shownTime;
    }

    static bool dateInitialized = false;
    static bool previousDateValid = false;
    static HgaTime previousDate = {};

    // Ha a dátum változott, frissítjük a dátumterületet
    if (!dateInitialized || previousDateValid != showTime || (showTime && (previousDate.year != shownTime.year || previousDate.month != shownTime.month || previousDate.day != shownTime.day))) {
        drawDate(shownTime, showTime);
        serviceSamples();
        dateInitialized = true;
        previousDateValid = showTime;
        previousDate = shownTime;
    }
}

/**
 * @brief Inicializálja a kijelzőt és elindítja a mintavételezést.
 *
 */
void setup() {
#ifdef __DEBUG__
    Serial.begin(115200);
#endif

    // Elindítjuk a mintavátelezést, és a keverőt is inicializáljuk.
    // A Spalsh alatt is csipogjon a rádió
    startSampling();

    lcd.begin();
    lcd.setContrast(65);
    lcd.setRotation(2);
    lcd.clearDisplay();
    lcd.setTextColor(BLACK);
    lcd.setFont();
    lcd.setTextSize(2);
    lcd.setCursor(5, 5);
    lcd.print(F("HGA22"));
    lcd.setTextSize(1);
    lcd.setCursor(27, 29);
    lcd.print(F("receiver"));
    lcd.display();
    delay(3000);

    lcd.clearDisplay();
    lcd.setFont();
    lcd.drawFastHLine(0, 8, 84, BLACK);
    lcd.display();

#ifdef __DEBUG__
    diagnostics.adcMin = 255;
    diagnosticsStartMs = millis();
#endif
}

/**
 * @brief Feldolgozza az ADC-puffert és rendszeresen frissíti a kijelzőt.
 *
 * Mintavesztéskor eldobja a hiányos jelfolyamot és alaphelyzetbe állítja
 * a dekódereket; új érvényes táviratig nem jelez szinkronállapotot.
 */
void loop() {

    // Mintavételezés feldolgozása
    serviceSamples();

    uint32_t now = millis();
    // Vcc mérés 60 másodpercenként
    if (!vccMeasured || static_cast<uint32_t>(now - lastVccMeasurementMs) >= 60000UL) {
        lastVccMeasurementMs = now;
        vccMeasured = true;
        vccValid = readVccInVolts(vccVolts);
        now = millis();
    }
    advanceClock(now);

#ifdef __DEBUG__
    serviceDiagnostics(now);
#endif

    // Kijelző frissítése másodpercenként
    static uint32_t lastDisplay = 0;
    if (static_cast<uint32_t>(now - lastDisplay) >= 1000) {
        lastDisplay = now;
        drawDisplay(now);
    }
}
