/**
 * @file HgaCarrierDetector.h
 * @brief A vivőjel észlelése.
 *  Amikor a rendszer nem továbbít felhasználói adatokat (üresjáratban/szünetekben van), nem a frekvenciáját változtatja meg, hanem időszinkronizációs jeleket (időkódot) sugároz 12–15 másodpercenként.
 *  A nyilvános spektrum-megfigyelés szerint a nyugalmi vivő 135,43 kHz;
 *  a táviratok alatt a jel 135,77 kHz-re tér ki. Ezért a nyugalmi sípolás
 *  az FSK alacsonyabb frekvenciájának felel meg.
 * Ezt a sipolást figyeljük a "vivőjel" észlelése során.
 *
 */
#pragma once

#include <stdint.h>

/**
 * @brief A két keresett FSK-frekvencia körüli tartós vételt vizsgálja.
 *
 * A Goertzel-energiát a teljes ablak váltakozó energiájához viszonyítja.
 * A bemeneteket 10 ms-onként várja. Egy közeli frekvenciájú tartós zavar
 * önmagában nem különböztethető meg a vivőtől.
 */
class HgaCarrierDetector {

  public:
    /**
     * @brief Elveti a vételjelzést és a hozzá tartozó időzítést.
     */
    void reset() {
        hits_ = misses_ = 0;
        present_ = false;
    }

    /**
     * @brief Egy frekvenciaelemzés alapján frissíti a vételjelzést.
     *
     * @param low Az alsó frekvencia relatív energiája.
     * @param high A felső frekvencia relatív energiája.
     * @param acEnergy A teljes ablak váltakozó energiája.
     * @return Az aktuális, hiszterézissel kezelt vételjelzés.
     */
    bool push(int32_t low, int32_t high, uint32_t acEnergy) {

        // A vételjelzéshez a csúcsértéket és a teljes ablak váltakozó energiáját hasonlítjuk össze.
        int32_t peak = low > high ? low : high;

        // A vételjelzéshez a csúcsértéket és a teljes ablak váltakozó energiáját hasonlítjuk össze.
        bool detected = peak >= 200 && static_cast<uint32_t>(peak) * 5UL >= acEnergy * 40UL;

        // A vételjelzéshez a csúcsértéket és a teljes ablak váltakozó energiáját hasonlítjuk össze.
        if (detected) {
            misses_ = 0;

            // Ha észleltük a frekvenciát, a hiányokat nullázzuk.
            if (hits_ < 3) {
                ++hits_;
            }

            // Ha a találatok száma elérte a küszöböt, a vételjelzés aktív lesz.
            if (hits_ == 3) {
                present_ = true;
            }

        } else { // Ha nem észleltük a frekvenciát, a találatokat nullázzuk és a hiányokat növeljük.
            hits_ = 0;

            // Ha a frekvencia nem észlelhető, növeljük a hiányok számát.
            if (present_ && ++misses_ >= 100) {
                present_ = false;
                misses_ = 0;
            }
        }

        return present_;
    }

  private:
    uint8_t hits_ = 0, misses_ = 0; // A találatok és hiányok száma.
    bool present_ = false;          // A vételjelzés állapota.
};
