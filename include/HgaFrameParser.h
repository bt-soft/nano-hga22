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
    bool push(uint8_t b, HgaTime &time, uint32_t now);

  private:
    uint8_t frame_[16] = {};       // A 10 bájtos időkeret tárolására szolgáló tömb
    uint8_t used_ = 0;             // A keretben felhasznált bájtok száma
    uint8_t discardRemaining_ = 0; // Az átugrandó nem időkeret hátralévő bájtjai
    uint32_t lastByteMs_ = 0;      // Az utolsó bájt időbélyege milliszekundumban
};
