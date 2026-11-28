/**
 * @file HgaReceiver.h
 * @brief HGA22 vevőhöz kapcsolódó típusok és segédfüggvények.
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

/**
 * @brief Két Goertzel-szűrővel méri az FSK két frekvenciájának energiáját.
 *
 * 8 kHz-es mintavételt feltételez; egy ablak 40 mintából áll, az újabb
 * eredmények 10 mintánként készülnek. A célfrekvenciák kísérletileg 1900 Hz
 * és 2240 Hz; az energiák relatív, nem kalibrált értékek. A szűrők az
 * aktuális ablak átlagával távolítják el az egyenkomponenst.
 */
class HgaGoertzel {
  public:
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
        low = energy(2571, mean);          // Alacsony frekvencia energiája
        high = energy(-6140, mean);        // Magas frekvencia energiája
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
};

/**
 * @brief A két keresett FSK-frekvencia körüli tartós vételt vizsgálja.
 *
 * A Goertzel-energiát a teljes ablak váltakozó energiájához viszonyítja.
 * A bemeneteket 10 ms-onként várja. Egy közeli frekvenciájú tartós zavar
 * önmagában nem különböztethető meg a vivőtől.
 */
class HgaCarrierDetector {
  public:
    /** @brief Elveti a vételjelzést és a hozzá tartozó időzítést. */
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

/**
 * @brief EFR-táviratokat keretez és érvényes időadatot keres.
 *
 * A változó hosszúságú keret alakja: 68 L L 68, L adatbájt, additív ellenőrzőösszeg, 16.
 * Időadatként csak a 10 bájtos, 0 című keretet fogadja el; a dátum- és időmezőket bináris értékként értelmezi.
 * A félbeszakadt keretet két másodperc bájtszünet után eldobja.
 */
class HgaFrameParser {
  public:
    /** @brief Eldobja a részben összegyűjtött táviratot. */
    void reset() { used_ = 0; }

    /**
     * @brief Egy soros bájtot feldolgoz, és teljes keretnél ellenőrzi az időt.
     * @param b A következő dekódolt bájt.
     * @param[out] time Az érvényes időadat; csak siker esetén módosul.
     * @param now A bájt feldolgozásának időpontja ezredmásodpercben.
     * @return Igaz, ha érvényes időtáviratból új időadatot adott vissza.
     */
    bool push(uint8_t b, HgaTime &time, uint32_t now) {

        // Ha két másodpercig nem érkezett bájt, a részben összegyűjtött keretet eldobjuk.
        if (used_ != 0 && static_cast<uint32_t>(now - lastByteMs_) >= 2000UL) {
            reset();
        }

        lastByteMs_ = now;
        if (used_ == 0) {
            // Várjuk a keret kezdő bájtját (0x68).
            if (b == 0x68) {
                frame_[used_++] = b;
            }
            return false;
        }

        frame_[used_++] = b;

        // A következő bájt hozzáadása a kerethez.
        if ((used_ == 2 && (b < 3 || b > 19)) || (used_ == 3 && b != frame_[1]) || (used_ == 4 && b != 0x68)) {
            used_ = 0;
            if (b == 0x68) {
                frame_[used_++] = b;
            }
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
    uint8_t frame_[25] = {};  // A keret bájtjai
    uint8_t used_ = 0;        // A keretben felhasznált bájtok száma
    uint32_t lastByteMs_ = 0; // Az utolsó bájt időbélyege milliszekundumban
};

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
