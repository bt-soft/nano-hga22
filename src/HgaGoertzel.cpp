#include "HgaGoertzel.h"

#if HGA_AUTO_TUNE
int16_t HgaGoertzel::coefficient(uint16_t frequency) {
    float value = 32768.0f * cosf(6.28318530718f * frequency / 8000.0f);
    return static_cast<int16_t>(value >= 0 ? value + 0.5f : value - 0.5f);
}
#endif

#if HGA_AUTO_TUNE
void HgaGoertzel::setLowFrequency(uint16_t frequency) {
    lowCoefficient_ = frequency == 1900 ? 2571 : coefficient(frequency);
    highCoefficient_ = frequency == 1900 ? -6140 : coefficient(frequency + 340);
}
#endif

void HgaGoertzel::reset() {
    pos_ = 0;   // ablak pozíciójának visszaállítása
    count_ = 0; // eddig gyűjtött minták száma
    hop_ = 0;   // minták száma az utolsó eredmény óta
    sum_ = 0;   // ablak összege
}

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
#if HGA_AUTO_TUNE
    low = energy(lowCoefficient_, mean);
    high = energy(highCoefficient_, mean);
#else
    low = energy(2571, mean);
    high = energy(-6140, mean);
#endif
    return true;
}

bool HgaGoertzel::acEnergy(uint32_t &result) const {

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

int32_t HgaGoertzel::energy(int16_t coefficient, int16_t mean) const {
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
