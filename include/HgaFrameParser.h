/**
 * @file HgaFrameParser.h
 * @brief Érvényes EFR CP56Time2a időadatot keres.
 */
#pragma once

#include <stdint.h>

#include "HgaTime.h"
#include "defines.h"

/**
 * @brief EFR-táviratokat keretez és érvényes CP56Time2a időadatot keres.
 *
 * A változó hosszúságú keret alakja: 68 L L 68, L bájt (vezérlő, A1, A2, adat), additív ellenőrzőösszeg, 16.
 * Időadatként csak a 10 bájtos, 0 című keretet fogadja el; a dátum- és időmezőket bináris értékként értelmezi.
 * Debug módban jelzi az FF FF cím felismerését, és az érvényes keretek adatmezőjét is elérhetővé teszi.
 * A félbeszakadt keretet két másodperc bájtszünet után eldobja.
 */
class HgaFrameParser {
  public:
    static constexpr uint32_t FRAME_TIMEOUT_MS = 2000UL;

    /**
     * @brief Eldobja a részben összegyűjtött táviratot.
     */
    void reset() {
        used_ = 0;
        discardRemaining_ = 0;
#ifdef __DEBUG__
        broadcastReady_ = false;
#endif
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

    /** @brief Jelzi, hogy a keret és a közelmúltbeli bájtok alapján vételi szünet van-e. */
    bool idle(uint32_t now) const {
        uint32_t elapsed = now - lastByteMs_;
        return elapsed >= 100UL && (!(used_ || discardRemaining_) || elapsed >= FRAME_TIMEOUT_MS);
    }

#ifdef __DEBUG__
    /** @brief Az utolsó feldolgozott bájt a broadcast cím második bájtja volt. */
    bool broadcastAddressReady() const { return used_ == 7 && frame_[5] == 0xFF && frame_[6] == 0xFF; }
    /** @brief Az utolsó feldolgozott bájt érvényes broadcast keretet zárt le. */
    bool broadcastReady() const { return broadcastReady_; }
    /** @brief Az adatmező a következő push vagy reset hívásig használható. */
    const uint8_t *broadcastData() const { return &frame_[7]; }
    uint8_t broadcastLength() const { return frame_[1] - 3; }
    uint8_t broadcastControl() const { return frame_[4]; }
#endif

  private:
#ifdef __DEBUG__
    uint8_t frame_[25] = {};       // A legfeljebb 19 adatbájtos keret tárolása
    bool broadcastReady_ = false;
#else
    uint8_t frame_[16] = {};       // A 10 bájtos időkeret tárolására szolgáló tömb
#endif
    uint8_t used_ = 0;             // A keretben felhasznált bájtok száma
    uint8_t discardRemaining_ = 0; // Az átugrandó nem időkeret hátralévő bájtjai
    uint32_t lastByteMs_ = 0;      // Az utolsó bájt időbélyege milliszekundumban
};
