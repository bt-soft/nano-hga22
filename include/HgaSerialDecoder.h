/**
 * @file HgaSerialDecoder.h
 * @brief Az FSK-döntésekből 200 Bd sebességű, 8E1 formátumú bájtokat dekódol.
 */
#pragma once

#include <stdint.h>

/**
 * @brief Az FSK-döntésekből 200 Bd sebességű, 8E1 formátumú bájtokat dekódol.
 *
 * Bitenként négy frekvenciadöntést vár, azaz a döntések névleg 1,25 ms
 * távolságra vannak. Ellenőrzi a startbitet, a páros paritást és a stopbitet.
 */
class HgaSerialDecoder {
  public:
    /** @brief Az opcionálisan korábbi mintavételezés egy döntéssel előrébb van. */
    explicit HgaSerialDecoder(bool earlySampling = false) : earlySampling_(earlySampling) {}

    /** @brief Eldobja a részlegesen vett bájtot és új startbitre vár. */
    void reset() {
        state_ = 0;
        previous_ = false;
        wait_ = 0;
    }

    /**
     * @brief Feldolgoz egy frekvenciadöntést a soros állapotgépben.
     *
     * @param bit Az aktuális döntés: igaz a magasabb, hamis az alacsonyabb frekvencia esetén.
     * @param[out] out Az elkészült bájt; csak siker esetén módosul.
     * @return Igaz, ha érvényes paritású és stopbitű bájt készült el.
     */
    bool push(bool bit, uint8_t &out) {

        // Startbit keresése
        if (state_ == 0) {

            // Startbit feltétele: előző bit magas, aktuális bit alacsony
            if (previous_ && !bit) {
                state_ = 1;
                wait_ = earlySampling_ ? 1 : 2;
            }
            previous_ = bit;
            return false;
        }

        previous_ = bit;
        if (--wait_ != 0) {
            return false;
        }
        wait_ = 4;

        // Startbit ellenőrzése és az adatbitek előkészítése
        if (state_ == 1) {
            if (bit) {
                state_ = 0;
            } else {
                value_ = 0;
                parity_ = 0;
                state_ = 2;
            }

        } else if (state_ <= 9) { // Adatbitek feldolgozása
            if (bit) {
                value_ |= static_cast<uint8_t>(1U << (state_ - 2));
                parity_ ^= 1;
            }
            ++state_;

        } else if (state_ == 10) { // Paritásbit feldolgozása
            parity_ ^= bit ? 1 : 0;
            state_ = 11;

        } else { // Stopbit ellenőrzése
            state_ = 0;
            if (bit && parity_ == 0) {
                out = value_;
                return true;
            }
        }
        return false;
    }

  private:
    uint8_t state_ = 0;     // Soros állapotgép aktuális állapota
    uint8_t wait_ = 0;      // Várakozási számláló a mintavételezéshez
    uint8_t value_ = 0;     // Az aktuális bájt értéke
    uint8_t parity_ = 0;    // Páros paritás számítása
    bool previous_ = false; // Az előző bit értéke
    bool earlySampling_;    // Opcionális korábbi mintavételezés flag
};
