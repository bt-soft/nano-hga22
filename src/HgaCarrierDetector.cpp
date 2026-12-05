#include "HgaCarrierDetector.h"

bool HgaCarrierDetector::push(int32_t low, int32_t high, uint32_t acEnergy) {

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
