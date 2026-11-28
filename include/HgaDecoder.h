#pragma once

#include "HgaFrameParser.h"
#include "HgaSerialDecoder.h"

/**
 * @brief A párhuzamos dekóderek azonosítói.
 * @note A NORMAL a normál dekódert, az INVERTED a fordított bitrendű dekódert, a COMPENSATED a kompenzált dekódert, az EARLY az előzetes mintavételezést jelöli.
 */
enum class HgaDecoderKind : uint8_t { NORMAL, INVERTED, COMPENSATED, EARLY };

/**
 * @brief Egy bitdöntés feldolgozásának eredménye.
 * @note NONE: nincs új bit, BYTE: új bájt, TIME: új időpont.
 */
enum class HgaDecodeResult : uint8_t { NONE, BYTE, TIME };

/**
 * @brief Egy soros dekóder és a hozzá tartozó táviratellenőrző.
 * @note A dekóder a bejövő biteket sorosan dolgozza fel, és a táviratellenőrző segítségével ellenőrzi a keretek épségét.
 */
class HgaDecoder {
  public:
    /**
     * @brief Konstruktor a dekóder inicializálásához.
     * @param earlySampling Ha true, az előzetes mintavételezést használja.
     */
    explicit HgaDecoder(bool earlySampling = false) : serial_(earlySampling) {}

    /**
     * @brief A dekóder és a táviratellenőrző állapotának visszaállítása.
     */
    void reset() {
        serial_.reset();
        parser_.reset();
    }

    /**
     * @brief Egy bit feldolgozása a dekóderben.
     * @param bit A feldolgozandó bit.
     * @param time A jelenlegi időpont.
     * @param now A rendszeridő.
     * @return A feldolgozás eredménye.
     */
    HgaDecodeResult push(bool bit, HgaTime &time, uint32_t now) {
        uint8_t byteValue;
        if (!serial_.push(bit, byteValue))
            return HgaDecodeResult::NONE;
        return parser_.push(byteValue, time, now) ? HgaDecodeResult::TIME : HgaDecodeResult::BYTE;
    }

  private:
    /**
     * @brief A soros dekóder példánya.
     */
    HgaSerialDecoder serial_;

    /**
     * @brief A táviratellenőrző példánya.
     */
    HgaFrameParser parser_;
};
