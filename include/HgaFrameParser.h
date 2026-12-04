/**
 * @file HgaFrameParser.h
 * @brief EFR-táviratokat keretez és érvényes időadatot keres.
 */
#pragma once

#include <stdint.h>

#include "HgaTime.h"

/**
 * @brief EFR-táviratokat keretez és érvényes időadatot keres.
 *
 * A változó hosszúságú keret alakja: 68 L L 68, L adatbájt, additív ellenőrzőösszeg, 16.
 * Időadatként csak a 10 bájtos, 0 című keretet fogadja el; a dátum- és időmezőket bináris értékként értelmezi.
 * A félbeszakadt keretet két másodperc bájtszünet után eldobja.
 */
class HgaFrameParser {
  public:
    /**
     * @brief Eldobja a részben összegyűjtött táviratot.
     */
    void reset() {
        used_ = 0;
        discardRemaining_ = 0;
    }

    /**
     * @brief Egy soros bájtot feldolgoz, és teljes keretnél ellenőrzi az időt.
     *
     * @param b A következő dekódolt bájt.
     * @param[out] time Az érvényes időadat; csak siker esetén módosul.
     * @param now A bájt feldolgozásának időpontja ezredmásodpercben.
     * @return Igaz, ha érvényes időtáviratból új időadatot adott vissza.
     */
    bool push(uint8_t b, HgaTime &time, uint32_t now) {

        // Ha két másodpercig nem érkezett bájt, a részben összegyűjtött keretet eldobjuk.
        if ((used_ != 0 || discardRemaining_ != 0) &&
            static_cast<uint32_t>(now - lastByteMs_) >= 2000UL) {
            reset();
        }

        lastByteMs_ = now;
        if (discardRemaining_ != 0) {
            --discardRemaining_;
            return false;
        }

        if (used_ == 0) {
            // Várjuk a keret kezdő bájtját (0x68).
            if (b == 0x68) {
                frame_[used_++] = b;
            }
            return false;
        }

        frame_[used_++] = b;

        // A következő bájt hozzáadása a kerethez.
        if (used_ == 2 && (b < 3 || b > 19)) {
            used_ = 0;
            if (b == 0x68) {
                frame_[used_++] = b;
            }
            return false;
        }

        if ((used_ == 3 && b != frame_[1]) || (used_ == 4 && b != 0x68)) {
            used_ = 0;
            if (b == 0x68) {
                frame_[used_++] = b;
            }
            return false;
        }

        // A nem időkereteket a fejléc ellenőrzése után, tárolás nélkül átugorjuk.
        if (used_ == 4 && frame_[1] != 10) {
            discardRemaining_ = static_cast<uint8_t>(frame_[1] + 2);
            used_ = 0;
            return false;
        }

        // Ellenőrizzük, hogy a keret elérte-e a minimális hosszát.
        if (used_ < 4 || used_ < static_cast<uint8_t>(frame_[1] + 6)) {
            // A keret még nem érte el a teljes hosszát.
            return false;
        }

        uint8_t length = frame_[1];
        uint8_t sum = 0;
        // Kiszámoljuk az adatbájtok additív ellenőrzőösszegét.
        for (uint8_t i = 0; i < length; ++i) {
            sum += frame_[4 + i];
        }

        // Ellenőrizzük az ellenőrzőösszeget és a keret formátumát.
        bool valid = frame_[4 + length] == sum && frame_[5 + length] == 0x16 && length == 10 && frame_[5] == 0 && frame_[6] == 0;

        // Ha a keret érvényes, megpróbáljuk megszerezni az időadatokat.
        if (valid) {
            HgaTime t;

            // Kiolvassuk az időadatokat a keretből.
            t.millisecond = static_cast<uint16_t>(frame_[7]) | (static_cast<uint16_t>(frame_[8] & 3) << 8);

            // Másodperc és a perc
            t.second = frame_[8] >> 2;
            // Perc és az óra
            t.minute = frame_[9] & 0x3f;
            // Óra és a nyári idő
            t.hour = frame_[10] & 0x1f;
            t.summerTime = (frame_[10] & 0x80) != 0;
            // Nap, hónap és év
            t.day = frame_[11] & 0x1f;
            // Hónap
            t.month = frame_[12] & 0x0f;
            // Év
            t.year = 2000 + (frame_[13] & 0x7f);

            // Ellenőrizzük az időadatok érvényességét: akkor valid az idő, ha minden mező érvényes.
            valid = !(frame_[9] & 0x80)                                       // Az érvényesség jelző bitje ne legyen beállítva
                    && t.millisecond < 1000                                   // Az ezredmásodperc értéke 0-999 között legyen
                    && t.second < 60                                          // A másodperc értéke 0-59 között legyen
                    && t.minute < 60                                          // A perc értéke 0-59 között legyen
                    && t.hour < 24                                            // Az óra értéke 0-23 között legyen
                    && t.month >= 1 && t.month <= 12                          // A hónap értéke 1-12 között legyen
                    && t.day >= 1 && t.day <= hgaDaysInMonth(t.year, t.month) // A nap értéke 1 és az adott hónap napjainak száma között legyen
                    && frame_[13] <= 99;                                      // Az év utolsó két számjegye 0-99 között legyen

            // Ha az időadatok érvényesek, frissítjük a time változót.
            if (valid) {
                time = t;
            }
        }

        // Ha a keret érvénytelen volt, a time változó nem frissül, de a used_ bájt számláló nullázódik.
        used_ = 0;

        // Ha a keret érvénytelen volt, a time változó nem frissül, de a used_ bájt számláló nullázódik.
        return valid;
    }

  private:
    uint8_t frame_[16] = {};       // A 10 bájtos időkeret tárolására szolgáló tömb
    uint8_t used_ = 0;             // A keretben felhasznált bájtok száma
    uint8_t discardRemaining_ = 0; // Az átugrandó nem időkeret hátralévő bájtjai
    uint32_t lastByteMs_ = 0;      // Az utolsó bájt időbélyege milliszekundumban
};
