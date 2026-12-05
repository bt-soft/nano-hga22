/**
 * @file HgaDisplay.cpp
 * @brief A Nokia 5110-es kijelző kezelése
 */
#include <Adafruit_GFX.h>
#include <Adafruit_PCD8544.h>
#include <Arduino.h>
#include <Fonts/Picopixel.h>

#include "HgaDisplay.h"
#include "HgaReceiver.h"
#include "HgaSampling.h"
#include "defines.h"

// A kijelző objektuma és inicializálása, a 6, 7 és 4 lábakhoz csatlakoztatjuk.
static Adafruit_PCD8544 lcd(6, 7, 4);

// A kijelzett SNR hangolható frissítési periódusa.
#define HGA_SNR_DISPLAY_UPDATE_INTERVAL_MS 1000UL
#define HGA_DISPLAY_ANTENNA_X (static_cast<uint8_t>(9))

/**
 * @brief Formázza az SNR szöveget a kijelzőre.
 *
 * @param text A formázott szöveg tárolására szolgáló buffer.
 * @param valid Igaz, ha az SNR érték érvényes.
 * @param snrDb A jel-zaj arány dB-ben.
 */
static void formatSnrText(char *text, bool valid, int8_t snrDb) {
    if (!valid) {
        text[0] = '-';
        text[1] = '-';
        text[2] = 'd';
        text[3] = 'B';
        text[4] = '\0';
        return;
    }
    // A jel-zaj arány dB-ben.
    int16_t magnitude = snrDb;
    *text++ = magnitude < 0 ? '-' : '+';
    if (magnitude < 0) {
        magnitude = -magnitude;
    }
    if (magnitude >= 10) {
        *text++ = static_cast<char>('0' + magnitude / 10);
    }
    *text++ = static_cast<char>('0' + magnitude % 10);
    *text++ = 'd';
    *text++ = 'B';
    *text = '\0';
}

/**
 * @brief Formázza a feszültség szöveget a kijelzőre.
 *
 * @param text A formázott szöveg tárolására szolgáló buffer.
 * @param voltageHundredths A feszültség századrészekben.
 */
static void formatVoltageText(char *text, uint16_t voltageHundredths) {
    char reversedDigits[5];
    uint8_t digitCount = 0;
    uint16_t wholeVolts = voltageHundredths / 100;
    do {
        reversedDigits[digitCount++] = static_cast<char>('0' + wholeVolts % 10);
        wholeVolts /= 10;
    } while (wholeVolts != 0);

    while (digitCount != 0) {
        *text++ = reversedDigits[--digitCount];
    }
    *text++ = '.';
    *text++ = static_cast<char>('0' + (voltageHundredths / 10) % 10);
    *text++ = static_cast<char>('0' + voltageHundredths % 10);
    *text++ = 'V';
    *text = '\0';
}

/**
 * @brief Jobb oldali státusz szöveg kiírása a kijelzőre.
 *
 * @param text A kiírandó szöveg.
 */
static void printVoltage(const char *text) {
    int16_t boundsX;
    int16_t boundsY;
    uint16_t textWidth;
    uint16_t textHeight;
    lcd.getTextBounds(text, 0, 0, &boundsX, &boundsY, &textWidth, &textHeight);
    lcd.setCursor(84 - textWidth - boundsX, 5);
    lcd.print(text);
}

/**
 * @brief Kirajzolja a vivőjelző ikont a kijelzőre.
 * Ha nincs vivőjel, akkor nincs hullám az antenna körül.
 *
 * @param carrierPresent Igaz, ha vivő érzékelhető.
 */
static void drawCarrierIcon(bool carrierPresent) {
    lcd.fillRect(0, 0, 16, 7, WHITE);

    // Antenna rajzolása a státuszsáv bal oldalán.
    lcd.drawFastVLine(HGA_DISPLAY_ANTENNA_X, 3, 4, BLACK);
    lcd.drawFastHLine(6, 6, 7, BLACK);
    lcd.drawPixel(HGA_DISPLAY_ANTENNA_X, 2, BLACK);

    // Ha nincs vivőjel, akkor nem rajzoljuk ki a hullámokat az antenna körül.
    if (!carrierPresent) {
        return;
    }

    // Hullám az antenna körül, a bal oldalra
    lcd.drawPixel(7, 2, BLACK);
    lcd.drawPixel(6, 3, BLACK);
    lcd.drawPixel(5, 4, BLACK);
    lcd.drawPixel(6, 5, BLACK);

    // hullám az antenna körül, a jobb oldalra
    lcd.drawPixel(11, 2, BLACK);
    lcd.drawPixel(12, 3, BLACK);
    lcd.drawPixel(13, 4, BLACK);
    lcd.drawPixel(12, 5, BLACK);

    // hullám az antenna körül, a bal oldalra feljebb
    lcd.drawPixel(5, 1, BLACK);
    lcd.drawPixel(4, 2, BLACK);
    lcd.drawPixel(3, 3, BLACK);
    lcd.drawPixel(3, 4, BLACK);
    lcd.drawPixel(4, 5, BLACK);

    // hullám az antenna körül, a jobb oldalra feljebb
    lcd.drawPixel(13, 1, BLACK);
    lcd.drawPixel(14, 2, BLACK);
    lcd.drawPixel(15, 3, BLACK);
    lcd.drawPixel(15, 4, BLACK);
    lcd.drawPixel(14, 5, BLACK);
}

/**
 * @brief Kirajzolja az SNR-becslést a dátum alatti szabad területre.
 *
 * @param valid Igaz, ha rendelkezésre áll SNR-becslés.
 * @param snrDb A becsült jel-zaj viszony dB-ben.
 * @param receiver A mintákat feldolgozó vevő.
 */
static void drawSignalToNoise(bool valid, int8_t snrDb, HgaReceiver &receiver) {

#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::SNR);
#endif
    HgaSampling::service(receiver);
    for (uint8_t x = 0; x < 84; x += 12) {
        lcd.fillRect(x, 42, 12, 6, WHITE);
        HgaSampling::service(receiver);
    }
    lcd.setFont(&Picopixel);
    lcd.setTextColor(BLACK, WHITE);
    lcd.setCursor(0, 47);

    lcd.print(F("SNR"));
    lcd.drawRect(14, 43, 49, 5, BLACK);
    HgaSampling::service(receiver);

    int16_t boundedDb = snrDb;
    if (boundedDb < -20) {
        boundedDb = -20;
    } else if (boundedDb > 20) {
        boundedDb = 20;
    }

    // Számítás a kitöltési szélességhez a boundedDb alapján.
    uint8_t fillWidth = valid ? static_cast<uint8_t>((boundedDb + 20) * 47 / 40) : 0;
    for (uint8_t x = 0; x < fillWidth; x += 12) {
        uint8_t width = fillWidth - x;
        if (width > 12) {
            width = 12;
        }
        lcd.fillRect(15 + x, 44, width, 3, BLACK);
        HgaSampling::service(receiver);
    }

    char snrText[8];
    formatSnrText(snrText, valid, snrDb);

    // Szöveg határainak meghatározása a jobb oldali igazításhoz.
    int16_t boundsX;
    int16_t boundsY;
    uint16_t textWidth;
    uint16_t textHeight;
    lcd.getTextBounds(snrText, 0, 0, &boundsX, &boundsY, &textWidth, &textHeight);
    lcd.setCursor(84 - textWidth - boundsX, 47);
    lcd.print(snrText);
    lcd.setFont();
    lcd.display();
}

/**
 * @brief Kirajzolja a felső státuszsávot a kijelzőn.
 *
 * @param carrierPresent Igaz, ha vivő érzékelhető.
 * @param synced Igaz, ha a szinkronizáció jelen van.
 * @param updateCarrier Újra kell rajzolni a vivőjelzést.
 * @param updateSync Újra kell rajzolni a szinkronjelzést.
 * @param updateAgc Újra kell rajzolni az AGC-fokozatot.
 * @param updateVoltage Újra kell rajzolni a tápfeszültséget.
 */
static void drawStatusBar(bool carrierPresent, bool synced, bool updateCarrier, bool updateSync, bool updateAgc, bool updateVoltage, HgaReceiver &receiver, uint8_t agcGainIndex, float vccVolts, bool vccValid) {
#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::STATUS);
#endif
    lcd.setTextSize(1);
    lcd.setFont(&Picopixel);

    // Vivőjelzés frissítése a kijelzőn
    if (updateCarrier) {
        drawCarrierIcon(carrierPresent);
        // Mintavételezés feldolgozása a vivőjelzés rajzolása után
        HgaSampling::service(receiver);
    }

    // Szinkronjelzés frissítése a kijelzőn
    if (updateSync) {
        lcd.fillRect(47, 0, 18, 7, WHITE);
        lcd.drawCircle(56, 3, 3, BLACK);
        if (synced) {
            lcd.drawFastVLine(56, 1, 3, BLACK);
            lcd.drawFastHLine(56, 3, 3, BLACK);
        }
        // Mintavételezés feldolgozása a szinkronjelzés rajzolása után
        HgaSampling::service(receiver);
    }

    // AGC-erősítési fokozat frissítése a vivő- és szinkronjelzés között.
    if (updateAgc) {
        lcd.fillRect(28, 0, 12, 7, WHITE);
        lcd.setTextColor(BLACK);
        lcd.setCursor(30, 5);
        lcd.print('G');
        lcd.print(agcGainIndex);
        HgaSampling::service(receiver);
    }

    // Tápfeszültség frissítése a kijelzőn
    if (updateVoltage) {
        lcd.fillRect(62, 0, 22, 7, WHITE);
        lcd.setTextColor(BLACK);
        if (vccValid) {
            int16_t voltageHundredths = static_cast<int16_t>(vccVolts * 100.0f + 0.5f);
            char voltageText[8];
            formatVoltageText(voltageText, static_cast<uint16_t>(voltageHundredths));
            printVoltage(voltageText);
        } else {
            printVoltage("ERR");
        }
        // Mintavételezés feldolgozása a tápfeszültség rajzolása után
        HgaSampling::service(receiver);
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
static void drawTime(const HgaTime &time, bool valid, bool updateHoursMinutes, bool updateSeparator, bool updateTens, bool updateOnes, HgaReceiver &receiver) {
#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::TIME);
#endif
    lcd.setFont();

    // Óra és perc frissítése a kijelzőn
    if (updateHoursMinutes) {
        lcd.setTextSize(2);
        lcd.setTextColor(BLACK, WHITE);
        lcd.setCursor(0, 13);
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
            HgaSampling::service(receiver);
        }
    }

    // Másodperc frissítése a kijelzőn
    lcd.setTextSize(1);
    lcd.setTextColor(BLACK);

    // Másodperc előtti kettőspont frissítése
    if (updateSeparator) {
        lcd.setCursor(64, 20);
        lcd.print(':');
    }

    // Tizes számjegy frissítése
    if (updateTens) {
        lcd.fillRect(70, 20, 5, 7, WHITE);
        lcd.setCursor(70, 20);
        lcd.print(valid ? static_cast<char>('0' + time.second / 10) : '-');
    }

    // Egyes számjegy frissítése
    if (updateOnes) {
        lcd.fillRect(76, 20, 5, 7, WHITE);
        lcd.setCursor(76, 20);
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
static void drawDate(const HgaTime &time, bool valid, HgaReceiver &receiver) {

#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::DATE);
#endif
    lcd.setTextSize(1);
    lcd.setTextColor(BLACK, WHITE);
    lcd.setCursor(0, 30);

    if (valid) {

        // Év, hónap és nap kirajzolása a kijelzőn
        lcd.print(time.year);
        HgaSampling::service(receiver);

        // Hónap kirajzolása előtt a nullát hozzáadjuk, ha szükséges
        lcd.print('.');
        if (time.month < 10) {
            lcd.print('0');
        }
        lcd.print(time.month);
        HgaSampling::service(receiver);

        // Nap kirajzolása előtt a nullát hozzáadjuk, ha szükséges
        lcd.print('.');
        if (time.day < 10) {
            lcd.print('0');
        }
        lcd.print(time.day);
        HgaSampling::service(receiver);

    } else {

        // Érvénytelen dátum esetén kötőjelekkel jelöljük a helyeket
        for (uint8_t i = 0; i < 10; ++i) {
            lcd.write(i == 4 || i == 7 ? '.' : '-');
            HgaSampling::service(receiver);
        }
    }
    lcd.display();
}

/**
 * @brief Csak a megváltozott státusz-, idő- és dátumterületeket frissíti.
 * @param now A millis() aktuális értéke, ezredmásodpercben.
 */
void HgaDisplay::draw(uint32_t now, HgaReceiver &receiver, float vccVolts, bool vccValid) {

    HgaTime shownTime = receiver.time();
    bool showTime = receiver.hasTime();
    bool carrierPresent = receiver.carrierPresent();
    bool synced = receiver.synced(now);
    uint8_t agcGainIndex = receiver.agcGainIndex();
    int16_t voltageHundredths = vccValid ? static_cast<int16_t>(vccVolts * 100.0f + 0.5f) : -1;

    static bool statusInitialized = false;
    static bool previousCarrier = false;
    static bool previousSync = false;
    static uint8_t previousAgcGainIndex = 0xFF;
    static int16_t previousVoltageHundredths = -2;

    // Ellenőrizzük, hogy a státusz, szinkron, AGC-fokozat vagy feszültség változott-e
    bool carrierChanged = !statusInitialized || previousCarrier != carrierPresent;
    bool syncChanged = !statusInitialized || previousSync != synced;
    bool agcGainChanged = !statusInitialized || previousAgcGainIndex != agcGainIndex;
    bool voltageChanged = !statusInitialized || previousVoltageHundredths != voltageHundredths;

    // Változás esetén csak az érintett státuszsáv-területeket frissítjük
    if (carrierChanged || syncChanged || agcGainChanged || voltageChanged) {
        drawStatusBar(carrierPresent, synced, carrierChanged, syncChanged, agcGainChanged, voltageChanged, receiver, agcGainIndex, vccVolts, vccValid);
        HgaSampling::service(receiver);
        statusInitialized = true;
        previousCarrier = carrierPresent;
        previousSync = synced;
        previousAgcGainIndex = agcGainIndex;
        previousVoltageHundredths = voltageHundredths;
    }

    static bool timeInitialized = false;
    static bool previousTimeValid = false;
    static HgaTime previousTime = {};
    // Ellenőrizzük, hogy az idő érvényessége vagy az idő változott-e
    bool timeValidityChanged = !timeInitialized || previousTimeValid != showTime;
    bool hoursMinutesChanged = timeValidityChanged || (showTime && (previousTime.hour != shownTime.hour || previousTime.minute != shownTime.minute));
    bool secondsTensChanged = timeValidityChanged || (showTime && previousTime.second / 10 != shownTime.second / 10);
    bool secondsOnesChanged = timeValidityChanged || (showTime && previousTime.second % 10 != shownTime.second % 10);

    // Ha az idő változott, frissítjük az időterületet
    if (hoursMinutesChanged || secondsTensChanged || secondsOnesChanged) {
        drawTime(shownTime, showTime, hoursMinutesChanged, !timeInitialized, secondsTensChanged, secondsOnesChanged, receiver);
        HgaSampling::service(receiver);
        timeInitialized = true;
        previousTimeValid = showTime;
        previousTime = shownTime;
    }

    static bool dateInitialized = false;
    static bool previousDateValid = false;
    static HgaTime previousDate = {};

    // Ha a dátum változott, frissítjük a dátumterületet
    if (!dateInitialized || previousDateValid != showTime || (showTime && (previousDate.year != shownTime.year || previousDate.month != shownTime.month || previousDate.day != shownTime.day))) {
        drawDate(shownTime, showTime, receiver);
        HgaSampling::service(receiver);
        dateInitialized = true;
        previousDateValid = showTime;
        previousDate = shownTime;
    }
    // Ellenőrizzük, hogy a dátum érvényessége vagy a dátum változott-e
    static int32_t snrSampleSum = 0;
    static uint16_t snrSampleCount = 0;
    static uint32_t snrAccumulatedMs = 0;
    static uint32_t lastSnrSampleMs = 0;
    static bool previousIdleWhistle = false;
    static int8_t previousSnrDb = -21;
    static bool previousSnrValid = false;
    HgaSampling::service(receiver);
    bool idleWhistlePresent = receiver.idleWhistlePresent() && receiver.hasSnrEstimate();
    if (idleWhistlePresent) {
        if (previousIdleWhistle) {
            snrAccumulatedMs += static_cast<uint32_t>(now - lastSnrSampleMs);
        }
        lastSnrSampleMs = now;
        snrSampleSum += receiver.snrDb();
        ++snrSampleCount;
    }
    previousIdleWhistle = idleWhistlePresent;

    // Frissítjük az SNR kijelzést, ha szükséges
    if (snrSampleCount > 0 && snrAccumulatedMs >= HGA_SNR_DISPLAY_UPDATE_INTERVAL_MS) {
        int8_t averagedSnrDb = static_cast<int8_t>(snrSampleSum / snrSampleCount);
        bool snrChanged = !previousSnrValid || previousSnrDb != averagedSnrDb;
        if (snrChanged) {
#ifdef __DEBUG__
            HgaSampling::PhaseScope phase(HgaSampling::Phase::SNR);
#endif
            // Ha az SNR megváltozott, frissítjük a kijelzőt
            drawSignalToNoise(true, averagedSnrDb, receiver);
            HgaSampling::service(receiver);
            previousSnrDb = averagedSnrDb;
            previousSnrValid = true;
        }
        snrSampleSum = 0;
        snrSampleCount = 0;
        snrAccumulatedMs = 0;
    }
}

/**
 * @brief Inicializálja a kijelzőt.
 */
void HgaDisplay::begin() {
    lcd.begin();
    lcd.setContrast(60);
    lcd.setRotation(2);
    lcd.clearDisplay();
    lcd.setTextColor(BLACK);

    // Splash screen megjelenítése a kezdéskor.
    lcd.setFont();
    lcd.setTextSize(2);
    lcd.setCursor(5, 5);
    lcd.print(F("HGA22"));
    lcd.setTextSize(1);
    lcd.setCursor(27, 29);
    lcd.print(F("receiver"));
    lcd.display();

    delay(3000); // Várunk a splash screen eltűntetésével

    lcd.clearDisplay();
    lcd.setFont();
    lcd.drawFastHLine(0, 8, 84, BLACK);
    lcd.display();
}
