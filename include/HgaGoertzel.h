
/**
 * @file HgaGoertzel.h
 * @brief Két Goertzel-szűrővel méri az FSK két frekvenciájának energiáját.
 * A HGA_AUTO_TUNE makró engedélyezése esetén a szűrők automatikusan hangolódnak a célfrekvenciákhoz.
 */
#pragma once

#include <math.h>
#include <stdint.h>

#include "defines.h"

/**
 * @brief Két Goertzel-szűrővel méri az FSK két frekvenciájának energiáját.
 *
 * 8 kHz-es mintavételt feltételez; egy ablak 40 mintából áll, az újabb eredmények 10 mintánként készülnek.
 * A névleges célfrekvenciák 1900 Hz és 2240 Hz; az energiák relatív értékek.
 * A szűrők az aktuális ablak átlagával távolítják el az egyenkomponenst.
 */
class HgaGoertzel {
  public:
#if HGA_AUTO_TUNE
    static int16_t coefficient(uint16_t frequency) {
        float value = 32768.0f * cosf(6.28318530718f * frequency / 8000.0f);
        return static_cast<int16_t>(value >= 0 ? value + 0.5f : value - 0.5f);
    }

    void setLowFrequency(uint16_t frequency) {
        lowCoefficient_ = frequency == 1900 ? 2571 : coefficient(frequency);
        highCoefficient_ = frequency == 1900 ? -6140 : coefficient(frequency + 340);
    }

    int32_t probe(int16_t probeCoefficient) const { return energy(probeCoefficient, (sum_ + 20U) / 40U); }
#endif

    /** @brief Elveti az eddig gyűjtött mintákat és új ablakot kezd. */
    void reset() {
        pos_ = 0;   // ablak pozíciójának visszaállítása
        count_ = 0; // eddig gyűjtött minták száma
        hop_ = 0;   // minták száma az utolsó eredmény óta
        sum_ = 0;   // ablak összege
    }

    /**
     * @brief Egy mintát ad az ablakhoz, és szükség esetén új energiákat számít.
     *
     * @param sample Az ADC 8 bites, 128 körül előfeszített mintája.
     * @param[out] low Az alacsonyabb frekvencia energiája, ha van új eredmény.
     * @param[out] high A magasabb frekvencia energiája, ha van új eredmény.
     * @return Igaz, ha új eredményt írt a low és high paraméterekbe.
     */
    bool push(uint8_t sample, int32_t &low, int32_t &high) {

        // Ha az ablak már tele van, el kell távolítani a legrégebbi mintát az összegből.
        if (count_ == 40) {
            sum_ -= window_[pos_];
        }
        window_[pos_] = sample;
        sum_ += sample;
        // Az új mintát hozzáadjuk az ablakhoz és az összeghez.
        if (++pos_ == 40) {
            pos_ = 0;
        }
        // Ha az ablak még nem telt meg, növeljük a minták számát.
        if (count_ < 40 && ++count_ < 40) {
            return false;
        }
        // Ha az ablak már elég mintát tartalmaz, ellenőrizzük a hop számlálót.
        if (++hop_ < 10) {
            return false;
        }
        hop_ = 0;
        int16_t mean = (sum_ + 20U) / 40U; // Az ablak kerekített átlaga
#if HGA_AUTO_TUNE
        low = energy(lowCoefficient_, mean);
        high = energy(highCoefficient_, mean);
#else
        low = energy(2571, mean);
        high = energy(-6140, mean);
#endif
        return true;
    }

    /**
     * @brief A teljes ablak egyenkomponens nélküli energiáját méri.
     *
     * @param[out] result Az ablak relatív váltakozó energiája.
     * @return Igaz, ha már rendelkezésre áll teljes ablak.
     */
    bool acEnergy(uint32_t &result) const {

        // Ha az ablak még nem telt meg, nem tudunk AC energiát számítani.
        if (count_ < 40) {
            return false;
        }
        int32_t sum = 0;
        uint32_t squares = 0;

        // Végigmegyünk az ablakon, és kiszámítjuk az egyes minták négyzetét és összegét.
        for (uint8_t i = 0; i < 40; ++i) {
            int16_t x = static_cast<int16_t>(window_[i]) - 128;
            sum += x;
            squares += static_cast<int32_t>(x) * x;
        }

        // Az összeg négyzetét levonjuk a négyzetek összegéből, hogy megkapjuk az AC energiát.
        result = squares - static_cast<uint32_t>(sum * sum) / 40;
        return true;
    }

  private:
    /**
     * @brief Kiszámítja az aktuális ablak energiáját egy Goertzel-együtthatóval.
     *
     * @param coefficient A 2·cos(2πf/fs) együttható Q14-es fixpontos alakja.
     * @param mean Az ablak kerekített átlaga.
     * @return Az adott frekvencia relatív energiája.
     */
    int32_t energy(int16_t coefficient, int16_t mean) const {
        int16_t a = 0, b = 0;
        uint8_t index = pos_;

        // Kezdő index az ablak aktuális pozíciója.
        for (uint8_t i = 0; i < 40; ++i) {
            // Az aktuális mintát az ablakból kivonjuk az átlaghoz képest.
            int16_t x = static_cast<int16_t>(window_[index]) - mean;
            if (++index == 40) {
                index = 0;
            }

            // Goertzel-algoritmus lépése: a következő állapot kiszámítása az aktuális mintából és az előző állapotokból.
            int16_t next = x + ((static_cast<int32_t>(coefficient) * a) >> 14) - b;
            b = a;
            a = next;
        }

        // Az energia kiszámítása a Goertzel-együttható és az állapotok alapján.
        return static_cast<int32_t>(a) * a + static_cast<int32_t>(b) * b - ((static_cast<int32_t>(coefficient) * a) >> 14) * b;
    }

    uint8_t window_[40] = {}; // Az aktuális ablak mintái.
    uint8_t pos_ = 0;         // Az aktuális pozíció az ablakban.
    uint8_t count_ = 0;       // A minták száma az ablakban.
    uint8_t hop_ = 0;         // A minták közötti lépésköz.
    uint16_t sum_ = 0;        // Az ablak mintáinak összege.
#if HGA_AUTO_TUNE
    int16_t lowCoefficient_ = 2571;
    int16_t highCoefficient_ = -6140;
#endif
};
