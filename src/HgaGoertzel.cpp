/**
 * @file HgaGoertzel.cpp
 * @brief HGA Goertzel algoritmus.
 */
#include "HgaGoertzel.h"

#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED || !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
/**
 * @brief Számítja ki a Goertzel-együtthatót a megadott frekvenciához.
 *
 * @param frequency A frekvencia, amelyhez az együtthatót számoljuk.
 * @return A Goertzel-együttható.
 */
int16_t HgaGoertzel::coefficient(uint16_t frequency) {
    float value = 32768.0f * cosf(6.28318530718f * frequency / 8000.0f);
    return value >= 0 ? value + 0.5f : value - 0.5f;
}
#endif

#if !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
/**
 * @brief Konstruktor a HgaGoertzel osztályhoz.
 * Inicializálja az alacsony és magas frekvenciákhoz tartozó Goertzel-együtthatókat.
 */
HgaGoertzel::HgaGoertzel() : lowCoefficient_(coefficient(HGA_LOW_FREQUENCY_DEFAULT)), highCoefficient_(coefficient(HGA_LOW_FREQUENCY_DEFAULT + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT)) {}
#endif

#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED
/**
 * @brief Beállítja az alacsony frekvenciát és a hozzá tartozó Goertzel-együtthatót.
 *
 * @param frequency Az új alacsony frekvencia.
 */
void HgaGoertzel::setLowFrequency(uint16_t frequency) {
#if HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    lowCoefficient_ = frequency == HGA_LOW_FREQUENCY_DEFAULT ? HGA_GOERTZEL_DEFAULT_LOW_COEFFICIENT : coefficient(frequency);
    highCoefficient_ = frequency == HGA_LOW_FREQUENCY_DEFAULT ? HGA_GOERTZEL_DEFAULT_HIGH_COEFFICIENT : coefficient(frequency + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT);
#else
    lowCoefficient_ = coefficient(frequency);
    highCoefficient_ = coefficient(frequency + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT);
#endif
}
#endif

/**
 * @brief Visszaállítja a Goertzel-ablak állapotát.
 * Az ablak pozícióját, a minták számát, a hop számlálót és az összegét nullázza.
 */
void HgaGoertzel::reset() {
    pos_ = 0;   // ablak pozíciójának visszaállítása
    count_ = 0; // eddig gyűjtött minták száma
    hop_ = 0;   // minták száma az utolsó eredmény óta
    sum_ = 0;   // ablak összege
}

/**
 * @brief Új mintát nyom az ablakba, és kiszámítja az alacsony és magas frekvenciák energiáját.
 *
 * @param sample Az új minta.
 * @param low Visszaadja az alacsony frekvencia energiáját.
 * @param high Visszaadja a magas frekvencia energiáját.
 * @return true, ha az ablak elég mintát tartalmaz az energia számításához, különben false.
 */
bool HgaGoertzel::push(uint8_t sample, int32_t &low, int32_t &high) {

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
#if HGA_AUTO_TUNE_ENABLED || HGA_TUNING_EEPROM_ENABLED || !HGA_GOERTZEL_PRECALCULATED_DEFAULTS
    low = energy(lowCoefficient_, mean);
    high = energy(highCoefficient_, mean);
#else
    low = energy(HGA_GOERTZEL_DEFAULT_LOW_COEFFICIENT, mean);
    high = energy(HGA_GOERTZEL_DEFAULT_HIGH_COEFFICIENT, mean);
#endif
    return true;
}
/**
 * @brief Kiszámítja az AC energiát az ablakban.
 *
 * @param result Visszaadja az AC energiát.
 * @return true, ha az ablak elég mintát tartalmaz az AC energia számításához, különben false.
 */
bool HgaGoertzel::acEnergy(uint32_t &result) const {

    // Ha az ablak még nem telt meg, nem tudunk AC energiát számítani.
    if (count_ < 40) {
        return false;
    }
    int32_t sum = static_cast<int32_t>(sum_) - 40L * 128;
    uint32_t squares = 0;

    // Az ablakösszeg már rendelkezésre áll, itt csak a négyzetösszeget számoljuk.
    for (uint8_t i = 0; i < 40; ++i) {
        int16_t x = window_[i] - 128;
        squares += x * x;
    }

    // Az összeg négyzetét levonjuk a négyzetek összegéből, hogy megkapjuk az AC energiát.
    result = squares - sum * sum / 40;
    return true;
}
/**
 * @brief Kiszámítja a Goertzel-energia értékét a megadott együttható és az ablak átlagának alapján.
 *
 * @param coefficient A Goertzel-együttható.
 * @param mean Az ablak átlaga.
 * @return A számított energia.
 */
int32_t HgaGoertzel::energy(int16_t coefficient, int16_t mean) const {
    int16_t a = 0, b = 0;
    uint8_t index = pos_;

    // Kezdő index az ablak aktuális pozíciója.
    for (uint8_t i = 0; i < 40; ++i) {
        // Az aktuális mintát az ablakból kivonjuk az átlaghoz képest.
        int16_t x = window_[index] - mean;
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
