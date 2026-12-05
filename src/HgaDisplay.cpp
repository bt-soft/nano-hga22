/**
 * @file HgaDisplay.cpp
 * @brief A Nokia 5110-eskijelző Kezelése.
 */
#include <Adafruit_GFX.h>
#include <Adafruit_PCD8544.h>
#include <Arduino.h>
#include <Fonts/Picopixel.h>
#include <avr/pgmspace.h>
#include <stdio.h>
#include <string.h>

#include "HgaDisplay.h"
#include "HgaReceiver.h"
#include "HgaSampling.h"
#include "defines.h"

// A kijelző objektuma és inicializálása
// HW SPI-t használunk: az SCLK a PD13-on, van a MOSI a PD11-en. (Az SPI MISO nincs használatban.)
// A D port 6, 7 és 5 lábakhoz csatlakoztatjuk: PD6 = DC, PD7 = CS, PD5 = RST.
static Adafruit_PCD8544 lcd(PD6, PD7, PD5);

// A kijelzett SNR hangolható frissítési periódusa.
#define HGA_SNR_DISPLAY_UPDATE_INTERVAL_MS 1000UL

#define HGA_DISPLAY_ANTENNA_X 9 // Az antenna X koordinátája a kijelzőn.

#define HGA_AGC_LABEL_X 0  // Az AGC-címke X koordinátája a kijelzőn.
#define HGA_AGC_VALUE_X 16 // Az AGC-fokozat értékének X koordinátája a kijelzőn.

#define HGA_SNR_LABEL_X 43       // Az SNR-címke X koordinátája a kijelzőn.
#define HGA_SNR_VALUE_END_X 75   // Az SNR-érték jobbra igazításának referencia (dB előtt).
#define HGA_SNR_UNIT_X 76        // Az SNR-érték "dB" felirat X koordinátája a kijelzőn.

/**
 * @brief Szöveg kiírása a kijelző jobb széléhez igazítva.
 *
 * @param text A kiírandó szöveg.
 * @param baseline A szöveg alapvonalának függőleges pozíciója.
 */
static void printRightAligned(const char *text, int16_t baseline) {
    int16_t boundsX;
    int16_t boundsY;
    uint16_t textWidth;
    uint16_t textHeight;
    lcd.getTextBounds(text, 0, 0, &boundsX, &boundsY, &textWidth, &textHeight);
    lcd.setCursor(84 - textWidth - boundsX, baseline);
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

    // Antenna rajzolása a fejléc bal oldalán.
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
 * @brief Frissíti a lábléc AGC-fokozatát és SNR-becslését.
 *
 * @param updateAgc Újra kell rajzolni az AGC-fokozatot.
 * @param agcGainIndex Az aktuális AGC-fokozat.
 * @param updateSnr Újra kell rajzolni az SNR-becslést.
 * @param valid Igaz, ha rendelkezésre áll kijelzett SNR-becslés.
 * @param snrDb A becsült jel-zaj viszony dB-ben.
 * @param receiver A mintákat feldolgozó vevő.
 */
static void drawFooter(bool updateAgc, uint8_t agcGainIndex, bool updateSnr, bool valid, int8_t snrDb, HgaReceiver &receiver) {

#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::SNR);
#endif
    lcd.setTextSize(1);
    lcd.setFont(&Picopixel);
    lcd.setTextColor(BLACK);

    if (updateAgc) {
        lcd.fillRect(HGA_AGC_VALUE_X, 42, 8, 6, WHITE);
        lcd.setCursor(HGA_AGC_VALUE_X, 47);
        lcd.print(agcGainIndex);
        HgaSampling::service(receiver);
    }

    if (updateSnr) {
        // Az SNR-érték tartomány törlése (az SNR: felirat után)
        lcd.fillRect(58, 42, 17, 6, WHITE);
        HgaSampling::service(receiver);
        
        // A jel-zaj arány dB-ben (csak a szám, jobbra igazított az SNR_VALUE_END_X előtt).
        char snrText[5];
        if (valid) {
            snprintf_P(snrText, sizeof(snrText), PSTR("%+d"), snrDb);
        } else {
            strcpy_P(snrText, PSTR("--"));
        }
        lcd.setCursor(0, 47);
        int16_t x, y;
        uint16_t w, h;
        lcd.getTextBounds(snrText, 0, 0, &x, &y, &w, &h);
        lcd.setCursor(HGA_SNR_VALUE_END_X - w, 47);
        lcd.print(snrText);
        HgaSampling::service(receiver);
    }
    lcd.setFont();
    lcd.display();
}

/**
 * @brief Kirajzolja a kijelző fejlécét.
 *
 * @param carrierPresent Igaz, ha vivő érzékelhető.
 * @param synced Igaz, ha a szinkronizáció jelen van.
 * @param updateCarrier Újra kell rajzolni a vivőjelzést.
 * @param updateSync Újra kell rajzolni a szinkronjelzést.
 * @param updateVoltage Újra kell rajzolni a tápfeszültséget.
 */
static void drawHeader(bool carrierPresent, bool synced, bool updateCarrier, bool updateSync, bool updateVoltage, HgaReceiver &receiver, float vccVolts, bool vccValid) {
#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::HEADER);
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
        lcd.fillRect(27, 0, 18, 7, WHITE);
        lcd.drawCircle(36, 3, 3, BLACK);
        if (synced) {
            lcd.drawFastVLine(36, 1, 3, BLACK);
            lcd.drawFastHLine(36, 3, 3, BLACK);
        }
        // Mintavételezés feldolgozása a szinkronjelzés rajzolása után
        HgaSampling::service(receiver);
    }

    // Tápfeszültség frissítése a kijelzőn
    if (updateVoltage) {
        lcd.fillRect(55, 0, 29, 7, WHITE);
        lcd.setTextColor(BLACK);
        if (vccValid) {
            char voltageText[12];
            dtostrf(vccVolts, 0, 2, voltageText);
            strcat(voltageText, "V");
            printRightAligned(voltageText, 5);
        } else {
            printRightAligned("ERR", 5);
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
 * @param updateSeconds Újra kell rajzolni a másodpercet.
 * @param receiver A mintákat feldolgozó vevő.
 */
static void drawTime(const HgaTime &time, bool valid, bool updateHoursMinutes, bool updateSeconds, HgaReceiver &receiver) {
#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::TIME);
#endif
    lcd.setFont();

    // Óra és perc frissítése a kijelzőn
    if (updateHoursMinutes) {
        lcd.setTextSize(2);
        lcd.setTextColor(BLACK, WHITE);
        lcd.setCursor(0, 13);
        char digits[8] = "--:--";
        if (valid) {
            snprintf_P(digits, sizeof(digits), PSTR("%02u:%02u"), static_cast<unsigned int>(time.hour), static_cast<unsigned int>(time.minute));
            HgaSampling::service(receiver);
        }

        // Mintavételezés feldolgozása az óra és perc rajzolása közben
        for (const char *digit = digits; *digit; ++digit) {
            lcd.write(*digit);
            HgaSampling::service(receiver);
        }
    }

    // Másodperc frissítése a kijelzőn
    if (updateSeconds) {
        char digits[4] = "--";
        if (valid) {
            snprintf_P(digits, sizeof(digits), PSTR("%02u"), static_cast<unsigned int>(time.second));
            HgaSampling::service(receiver);
        }
        lcd.setTextSize(1);
        lcd.setTextColor(BLACK, WHITE);
        lcd.setCursor(64, 20);
        lcd.write(':');
        for (const char *digit = digits; *digit; ++digit) {
            lcd.write(*digit);
            HgaSampling::service(receiver);
        }
    }
    lcd.display();
}

/**
 * @brief Kirajzolja a dátumot a kijelzőn.
 *
 * @param time Az aktuális idő.
 * @param valid Igaz, ha az idő érvényes.
 * @param receiver A mintákat feldolgozó vevő.
 */
static void drawDate(const HgaTime &time, bool valid, HgaReceiver &receiver) {

#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::DATE);
#endif
    lcd.setTextSize(1);
    lcd.setTextColor(BLACK, WHITE);
    lcd.setCursor(0, 30);

    char dateText[14] = "----.--.--";
    if (valid) {
        snprintf_P(dateText, sizeof(dateText), PSTR("%04u.%02u.%02u"), static_cast<unsigned int>(time.year), static_cast<unsigned int>(time.month), static_cast<unsigned int>(time.day));
        HgaSampling::service(receiver);
    }

    for (const char *character = dateText; *character; ++character) {
        lcd.write(*character);
        HgaSampling::service(receiver);
    }
    lcd.display();
}

/**
 * @brief Csak a megváltozott fejléc-, idő-, dátum- és láblécterületeket frissíti.
 * @param now A millis() aktuális értéke, ezredmásodpercben.
 */
void HgaDisplay::draw(uint32_t now, HgaReceiver &receiver, float vccVolts, bool vccValid) {

    HgaTime shownTime = receiver.time();
    bool showTime = receiver.hasTime();
    bool carrierPresent = receiver.carrierPresent();
    bool synced = receiver.synced(now);
    uint8_t agcGainIndex = receiver.agcGainIndex();
    static bool headerInitialized = false;
    static bool previousCarrier = false;
    static bool previousSync = false;
    static bool previousVccValid = false;
    static float previousVccVolts = 0.0f;

    // Ellenőrizzük, hogy a vivőjelzés, a szinkronjelzés vagy a feszültség változott-e
    bool carrierChanged = !headerInitialized || previousCarrier != carrierPresent;
    bool syncChanged = !headerInitialized || previousSync != synced;
    bool voltageChanged = !headerInitialized || previousVccValid != vccValid || (vccValid && previousVccVolts != vccVolts);

    // Változás esetén csak az érintett fejléc-területeket frissítjük
    if (carrierChanged || syncChanged || voltageChanged) {
        drawHeader(carrierPresent, synced, carrierChanged, syncChanged, voltageChanged, receiver, vccVolts, vccValid);
        HgaSampling::service(receiver);
        headerInitialized = true;
        previousCarrier = carrierPresent;
        previousSync = synced;
        previousVccValid = vccValid;
        previousVccVolts = vccVolts;
    }

    static bool timeInitialized = false;
    static bool previousTimeValid = false;
    static HgaTime previousTime = {};
    // Ellenőrizzük, hogy az idő érvényessége vagy az idő változott-e
    bool timeValidityChanged = !timeInitialized || previousTimeValid != showTime;
    bool hoursMinutesChanged = timeValidityChanged || (showTime && (previousTime.hour != shownTime.hour || previousTime.minute != shownTime.minute));
    bool secondsChanged = timeValidityChanged || (showTime && previousTime.second != shownTime.second);
    bool dateChanged = timeValidityChanged || (showTime && (previousTime.year != shownTime.year || previousTime.month != shownTime.month || previousTime.day != shownTime.day));

    // Ha az idő változott, frissítjük az időterületet
    if (hoursMinutesChanged || secondsChanged) {
        drawTime(shownTime, showTime, hoursMinutesChanged, secondsChanged, receiver);
        HgaSampling::service(receiver);
    }

    // Ha a dátum változott, frissítjük a dátumterületet
    if (dateChanged) {
        drawDate(shownTime, showTime, receiver);
        HgaSampling::service(receiver);
    }
    timeInitialized = true;
    previousTimeValid = showTime;
    previousTime = shownTime;
    static int32_t snrSampleSum = 0;
    static uint16_t snrSampleCount = 0;
    static uint32_t snrAccumulatedMs = 0;
    static uint32_t lastSnrSampleMs = 0;
    static bool previousIdleWhistle = false;
    static int8_t previousSnrDb = -21;
    static bool previousSnrValid = false;
    static bool footerInitialized = false;
    static uint8_t previousAgcGainIndex = 0xFF;
    bool snrChanged = !footerInitialized;
    HgaSampling::service(receiver);
    bool idleWhistlePresent = receiver.idleWhistlePresent() && receiver.hasSnrEstimate();
    if (idleWhistlePresent) {
        if (previousIdleWhistle) {
            snrAccumulatedMs += now - lastSnrSampleMs;
        }
        lastSnrSampleMs = now;
        snrSampleSum += receiver.snrDb();
        ++snrSampleCount;
    }
    previousIdleWhistle = idleWhistlePresent;

    // Frissítjük az SNR kijelzést, ha szükséges
    if (snrSampleCount > 0 && snrAccumulatedMs >= HGA_SNR_DISPLAY_UPDATE_INTERVAL_MS) {
        int8_t averagedSnrDb = snrSampleSum / snrSampleCount;
        snrChanged = snrChanged || !previousSnrValid || previousSnrDb != averagedSnrDb;
        if (snrChanged) {
            previousSnrDb = averagedSnrDb;
            previousSnrValid = true;
        }
        snrSampleSum = 0;
        snrSampleCount = 0;
        snrAccumulatedMs = 0;
    }

    // Frissítjük az AGC erősítés kijelzését, ha szükséges
    bool agcGainChanged = !footerInitialized || previousAgcGainIndex != agcGainIndex;
    if (agcGainChanged || snrChanged) {
        drawFooter(agcGainChanged, agcGainIndex, snrChanged, previousSnrValid, previousSnrDb, receiver);
        HgaSampling::service(receiver);
        previousAgcGainIndex = agcGainIndex;
        footerInitialized = true;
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

    // Felső vízszintes vonal
    lcd.drawFastHLine(0, 8, 84, BLACK);
    // Alsó vízszintes vonal
    lcd.drawFastHLine(0, 41, 84, BLACK);

    // Lábléc címkék és egységek megjelenítése
    lcd.setFont(&Picopixel);
    lcd.setCursor(HGA_AGC_LABEL_X, 47);
    lcd.print(F("AGC:"));
    lcd.setCursor(HGA_SNR_LABEL_X, 47);
    lcd.print(F("SNR:"));
    lcd.setCursor(HGA_SNR_UNIT_X, 47);
    lcd.print(F("dB"));
    lcd.setFont();
    lcd.display();
}
