/**
 * @file HgaDecoder.h
 * @brief A soros EFR dekóderek és a táviratellenőrző kezelése.
 */
#pragma once

#include "HgaFrameParser.h"
#include "HgaSerialDecoder.h"

/**
 * @brief A párhuzamos dekóderek azonosítói.
 * @note Az INVERTED a fordított bitrendű dekódert, a COMPENSATED a kompenzált dekódert, az EARLY az előzetes mintavételezést jelöli.
 */
enum class HgaDecoderKind : uint8_t { INVERTED = 1, COMPENSATED = 2, EARLY = 3 };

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
     * @param kind A dekóder típusa; a korai változat korábbi mintavételezést használ.
     */
    explicit HgaDecoder(HgaDecoderKind kind) : serial_(kind == HgaDecoderKind::EARLY), kind_(kind) {}

    /** @brief Visszaadja a dekóder létrehozásakor megadott típusát. */
    HgaDecoderKind kind() const { return kind_; }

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
     * @param byteValue Az elfogadott bájt; csak bájt vagy idő eredmény esetén érvényes.
     * @return A feldolgozás eredménye.
     */
    HgaDecodeResult push(bool bit, HgaTime &time, uint32_t now, uint8_t &byteValue) {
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

    /** @brief A dekóder típusa a diagnosztikai számláláshoz. */
    const HgaDecoderKind kind_;
};
