/**
 * @file HgaDisplay.cpp
 * @brief A Nokia 5110-eskijelző Kezelése.
 */
#include <Adafruit_GFX.h>
#include <Adafruit_PCD8544.h>
#include <Arduino.h>
#include <Fonts/Picopixel.h>
#include <avr/pgmspace.h>
#include <stdlib.h>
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

#define HGA_SNR_LABEL_X 48     // Az SNR-címke X koordinátája a kijelzőn.
#define HGA_SNR_VALUE_END_X 75 // Az SNR-érték jobbra igazításának referencia (dB előtt).
#define HGA_SNR_UNIT_X 76      // Az SNR-érték "dB" felirat X koordinátája a kijelzőn.

// A hét napjainak rövid magyar nevei
static const char weekdayNames[][4] PROGMEM = {"Het", "Ked", "Sze", "Csu", "Pen", "Szo", "Vas"};

// Vivő detektálása után az ikon
static const unsigned char PROGMEM icon_with_carrier[] = {
    0x48, 0x12, // .#..#......#..#.
    0x91, 0x89, // #..#...##...#..#
    0xA3, 0xC5, // #.#...####...#.#
    0xA1, 0x85, // #.#....##....#.#
    0x91, 0x89, // #..#...##...#..#
    0x49, 0x92, // .#..#..##..#..#.
    0x03, 0xC0  // ......####......
};

// Vivő detektálása nélkül az ikon (csak az antenna alapja látható)
static const unsigned char PROGMEM icon_no_carrier[] = {
    0x00, 0x00, // ................
    0x00, 0x00, // ................
    0x00, 0x80, // ........#.......
    0x00, 0x80, // ........#.......
    0x00, 0x80, // ........#.......
    0x00, 0x80, // ........#.......
    0x03, 0xC0  // ......####......
};

static char *appendNumber(char *output, uint16_t value, uint8_t minWidth) {
    char digits[6];
    utoa(value, digits, 10);
    uint8_t length = strlen(digits);
    for (uint8_t i = length; i < minWidth; ++i) {
        *output++ = '0';
    }
    memcpy(output, digits, length);
    return output + length;
}

/**
 * @brief Kirajzolja a vivőjelző ikont a kijelzőre.
 * Ha nincs vivőjel, akkor csak az antenna alapja látható.
 *
 * @param carrierPresent Igaz, ha vivő érzékelhető.
 */
static void drawCarrierIcon(bool carrierPresent) {
    lcd.fillRect(0, 0, 16, 7, WHITE);

    if (carrierPresent) {
        lcd.fillRect(0, 0, 16, 7, WHITE); // Explicit terület törlés
        lcd.drawBitmap(0, 0, icon_with_carrier, 16, 7, BLACK);
    } else {
        lcd.fillRect(0, 0, 16, 7, WHITE); // Explicit terület törlés
        lcd.drawBitmap(0, 0, icon_no_carrier, 16, 7, BLACK);
    }
}

/**
 * @brief Szöveg kiírása a kijelző jobb széléhez igazítva.
 *
 * @param text A kiírandó szöveg.
 * @param baseline A szöveg alapvonalának függőleges pozíciója.
 */
static void printRightAligned(const char *text, int16_t baseline, int16_t rightEdge = 84) {
    int16_t boundsX;
    int16_t boundsY;
    uint16_t textWidth;
    uint16_t textHeight;
    lcd.getTextBounds(text, 0, 0, &boundsX, &boundsY, &textWidth, &textHeight);
    lcd.setCursor(rightEdge - textWidth - boundsX, baseline);
    lcd.print(text);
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

    // AGC frissítése a láblécen
    if (updateAgc) {
        lcd.fillRect(HGA_AGC_VALUE_X, 42, 8, 6, WHITE);
        lcd.setCursor(HGA_AGC_VALUE_X, 47);
        lcd.print(agcGainIndex);
        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);
    }

    // SNR frissítése a láblécen
    if (updateSnr) {
        // Az SNR-érték tartomány törlése (az SNR: felirat után)
        lcd.fillRect(63, 42, 12, 6, WHITE);
        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);

        // A jel-zaj arány dB-ben (csak a szám, jobbra igazított az SNR_VALUE_END_X előtt).
        char snrText[5];
        if (valid) {
            char *end = snrText;
            *end++ = snrDb < 0 ? '-' : '+';
            uint16_t magnitude = snrDb < 0 ? -static_cast<int16_t>(snrDb) : snrDb;
            end = appendNumber(end, magnitude, 1);
            *end = '\0';
        } else {
            strcpy_P(snrText, PSTR("--"));
        }

        lcd.setCursor(0, 47);
        int16_t x, y;
        uint16_t w, h;
        lcd.getTextBounds(snrText, 0, 0, &x, &y, &w, &h);
        lcd.setCursor(HGA_SNR_VALUE_END_X - w, 47);
        lcd.print(snrText);

        // Ránézünk a vevőre is közben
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

    // Vivőjelzés frissítése a kijelzőn - az antennának rajzolunk jelzést
    if (updateCarrier) {
        drawCarrierIcon(carrierPresent);

        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);
    }

    // Szinkronjelzés frissítése a kijelzőn - az órának rajzolunk mutatókat (óra-szerű jelzés)
    if (updateSync) {
        lcd.fillRect(27, 0, 18, 7, WHITE);
        lcd.drawCircle(36, 3, 3, BLACK);
        if (synced) {
            lcd.drawFastVLine(36, 1, 3, BLACK);
            lcd.drawFastHLine(36, 3, 3, BLACK);
        }

        // Ránézünk a vevőre is közben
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

        // Ránézünk a vevőre is közben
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
 * @param updateHours Újra kell rajzolni az órát.
 * @param updateMinutes Újra kell rajzolni a percet.
 * @param updateSeconds Újra kell rajzolni a másodpercet.
 * @param receiver A mintákat feldolgozó vevő.
 */
static void drawTime(const HgaTime &time, bool valid, bool updateHours, bool updateMinutes, bool updateSeconds, HgaReceiver &receiver) {
#ifdef __DEBUG__
    HgaSampling::PhaseScope phase(HgaSampling::Phase::TIME);
#endif
    lcd.setFont();

    // Óra és perc frissítése a kijelzőn
#if !defined(__DEBUG__) || !HGA_DEBUG_SKIP_HOURS_MINUTES_REDRAW
    if (updateHours || updateMinutes) {
        lcd.setTextSize(2);
        lcd.setTextColor(BLACK, WHITE);

        if (updateHours) {
            char digits[3] = "--";
            if (valid) {
                appendNumber(digits, time.hour, 2);
            }
            lcd.setCursor(0, 13);

            for (const char *digit = digits; *digit; ++digit) {
                lcd.write(*digit);
                lcd.display();
                HgaSampling::service(receiver);
            }
        }

        if (updateMinutes) {
            lcd.setCursor(24, 13);
            lcd.write(':');
            lcd.display();
            HgaSampling::service(receiver);

            char digits[3] = "--";
            if (valid) {
                appendNumber(digits, time.minute, 2);
            }
            lcd.setCursor(36, 13);

            for (const char *digit = digits; *digit; ++digit) {
                lcd.write(*digit);
                lcd.display();
                HgaSampling::service(receiver);
            }
        }
    }
#endif

    // Másodperc frissítése a kijelzőn
    if (updateSeconds) {
        char digits[4] = "--";
        if (valid) {
            digits[0] = '0' + time.second / 10;
            digits[1] = '0' + time.second % 10;

            // Ránézünk a vevőre is közben
            HgaSampling::service(receiver);
        }
        lcd.setTextSize(1);
        lcd.setTextColor(BLACK, WHITE);
        lcd.setCursor(64, 20);
        lcd.write(':');

        // Kirajzoljuk másodpercet a kijelzőn
        for (const char *digit = digits; *digit; ++digit) {
            lcd.write(*digit);

            // Ránézünk a vevőre is közben
            HgaSampling::service(receiver);
        }
    }
    if (updateSeconds) {
        lcd.display();
        HgaSampling::service(receiver);
    }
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
    lcd.setFont();
    lcd.setCursor(0, 30);

    char dateText[14] = "----.--.--";
    char weekday[4] = "--";
    if (valid) {
        if (time.weekday >= 1 && time.weekday <= 7) {
            memcpy_P(weekday, weekdayNames[time.weekday - 1], sizeof(weekday));
        }
        char *end = appendNumber(dateText, time.year, 4);
        *end++ = '.';
        end = appendNumber(end, time.month, 2);
        *end++ = '.';
        end = appendNumber(end, time.day, 2);
        *end = '\0';
        // A korábbi 11 bájtos puffer legfeljebb 10 karaktert jelenített meg.
        dateText[10] = '\0';
        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);
    }

    // Kirajzoljuk a dátumot a kijelzőn
    for (const char *character = dateText; *character; ++character) {
        lcd.write(*character);

        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);
    }

    lcd.fillRect(60, 30, 24, 8, WHITE);
    lcd.setFont(&Picopixel);
    printRightAligned(weekday, 36, 81);
    HgaSampling::service(receiver);
    lcd.setFont();
    lcd.display();
}

/**
 * @brief Csak a megváltozott fejléc-, idő-, dátum- és láblécterületeket frissíti.
 * @param now A millis() aktuális értéke, ezredmásodpercben.
 */
void HgaDisplay::draw(uint32_t now, HgaReceiver &receiver, float vccVolts, bool vccValid) {

    // Aktuális állapot lekérése a vevőtől
    HgaTime shownTime = receiver.time();
    bool showTime = receiver.hasTime();
    bool carrierPresent = receiver.carrierPresent();
    bool synced = receiver.synced(now);
    uint8_t agcGainIndex = receiver.agcGainIndex();

    // Korábbi állapotok tárolása a fejléc frissítéséhez
    static bool headerInitialized = false;
    static bool previousCarrier = false;
    static bool previousSync = false;
    static bool previousVccValid = false;
    static float previousVccVolts = 0.0f;

    // Megállíptjuk, hogy mi  változott a fejlécben
    bool carrierChanged = !headerInitialized || previousCarrier != carrierPresent;
    bool syncChanged = !headerInitialized || previousSync != synced;
    bool voltageChanged = !headerInitialized || previousVccValid != vccValid || (vccValid && previousVccVolts != vccVolts);

    // Változás esetén csak az érintett fejléc-területeket frissítjük
    if (carrierChanged || syncChanged || voltageChanged) {

        // Kirajzoljuk a fejlécet a változásoknak megfelelően
        drawHeader(carrierPresent, synced, carrierChanged, syncChanged, voltageChanged, receiver, vccVolts, vccValid);

        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);

        headerInitialized = true;

        // Állapotok frissítése a következő ciklushoz
        previousCarrier = carrierPresent;
        previousSync = synced;
        previousVccValid = vccValid;
        previousVccVolts = vccVolts;
    }

    static bool timeInitialized = false;
    static bool previousTimeValid = false;
    static HgaTime previousTime = {};

    // Megállapítjuk, hogy az idő érvényessége vagy az idő változott-e
    bool timeValidityChanged = !timeInitialized || previousTimeValid != showTime;
    bool hoursChanged = timeValidityChanged || (showTime && previousTime.hour != shownTime.hour);
    bool minutesChanged = timeValidityChanged || (showTime && previousTime.minute != shownTime.minute);
    bool secondsChanged = timeValidityChanged || (showTime && previousTime.second != shownTime.second);
    bool dateChanged = timeValidityChanged || (showTime && (previousTime.year != shownTime.year || previousTime.month != shownTime.month || previousTime.day != shownTime.day));

    // Ha az idő változott, frissítjük az időterületet
    if (hoursChanged || minutesChanged || secondsChanged) {
        drawTime(shownTime, showTime, hoursChanged, minutesChanged, secondsChanged, receiver);
        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);
    }

    // Ha a dátum változott, frissítjük a dátumterületet
    if (dateChanged) {
        drawDate(shownTime, showTime, receiver);
        // Ránézünk a vevőre is közben
        HgaSampling::service(receiver);
    }

    timeInitialized = true;
    previousTimeValid = showTime;
    previousTime = shownTime;

    static int32_t snrSampleSum = 0;
    static uint16_t snrSampleCount = 0;
    static uint32_t snrAccumulatedMs = 0;
    static uint32_t lastSnrSampleMs = 0;

    // Előző állapotok a footer frissítéséhez
    static bool previousIdleWhistle = false;
    static int8_t previousSnrDb = -21;
    static bool previousSnrValid = false;
    static bool footerInitialized = false;
    static uint8_t previousAgcGainIndex = 0xFF;
    bool snrChanged = !footerInitialized;

    // Ránézünk a vevőre is közben
    HgaSampling::service(receiver);

    // Ha van idle whistle és SNR becslés, frissítjük a mintákat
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
        // Ránézünk a vevőre is közben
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

    lcd.setCursor(14, 27);
    lcd.print(F("EFR time"));

    lcd.setCursor(27, 39);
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
