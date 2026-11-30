/**
 * @file HgaTime.h
 * @brief HGA22 vevőhöz kapcsolódó idő és dátumtípusok és segédfüggvények.
 */
#pragma once

#include <stdint.h>

/** @brief Egy dekódolt helyi idő és dátum; a nyári idő jelzőjét is tárolja. */
struct HgaTime {
    uint16_t year;        /**< Teljes évszám. */
    uint16_t millisecond; /**< A másodpercen belüli ezredmásodperc. */
    uint8_t month;        /**< Hónap, 1–12. */
    uint8_t day;          /**< A hónap napja, 1-től. */
    uint8_t hour;         /**< Óra, 0–23. */
    uint8_t minute;       /**< Perc, 0–59. */
    uint8_t second;       /**< Másodperc, 0–59. */
    bool summerTime;      /**< A vett távirat nyári idő jelzőbitje. */
};

/**
 * @brief Megállapítja, hogy egy év szökőév-e a Gergely-naptár szerint.
 *
 * @param year A vizsgált évszám.
 * @return Igaz, ha az év szökőév.
 */
inline bool hgaLeapYear(uint16_t year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

/**
 * @brief Visszaadja a hónap napjainak számát.
 *
 * @param year A vizsgált évszám.
 * @param month A hónap sorszáma, 1–12.
 * @return A napok száma, érvénytelen hónap esetén 0.
 */
inline uint8_t hgaDaysInMonth(uint16_t year, uint8_t month) {
    // A hónap napjainak számát tároló tömb, szökőév figyelembevétele nélkül
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    // Szökőév esetén a február napjainak számát módosítjuk
    if (month < 1 || month > 12) {
        return 0;
    }

    // A hónap napjainak számát a tömbből vesszük, és ha február és szökőév, hozzáadunk 1-et.
    return days[month - 1] + (month == 2 && hgaLeapYear(year));
}

/**
 * @brief Egy másodperccel növeli az időt, kezelve a naptári átlépéseket.
 *
 * A bemenetnek érvényes dátumnak és időnek kell lennie. A nyári idő jelzőjét
 * nem módosítja, és a téli/nyári időszámítás közötti váltást nem számolja.
 *
 * @param[in,out] t A módosítandó idő és dátum.
 */
inline void hgaAdvanceSecond(HgaTime &t) {
    // Egy másodperc hozzáadása az időhöz, kezelve a naptári átlépéseket.
    if (++t.second < 60) {
        return;
    }
    // Ha a másodperc átlépte a 59-et, nullázzuk és folytatjuk a perc növelésével.
    t.second = 0;

    // Egy perc hozzáadása az időhöz, kezelve a naptári átlépéseket.
    if (++t.minute < 60) {
        return;
    }
    // Ha a perc átlépte a 59-et, nullázzuk és folytatjuk az óra növelésével.
    t.minute = 0;

    // Egy óra hozzáadása az időhöz, kezelve a naptári átlépéseket.
    if (++t.hour < 24) {
        return;
    }
    // Ha az óra átlépte a 23-at, nullázzuk és folytatjuk a nap növelésével.
    t.hour = 0;

    // Egy nap hozzáadása az időhöz, kezelve a hónap átlépését.
    if (++t.day <= hgaDaysInMonth(t.year, t.month)) {
        return;
    }
    // Ha a nap átlépte a hónap napjainak számát, nullázzuk és folytatjuk a hónap növelésével.
    t.day = 1;

    // Egy hónap hozzáadása az időhöz, kezelve az év átlépését.
    if (++t.month <= 12) {
        return;
    }
    // Ha a hónap átlépte a 12-t, nullázzuk és folytatjuk az év növelésével.
    t.month = 1;

    // Egy év hozzáadása az időhöz.
    ++t.year;
}
