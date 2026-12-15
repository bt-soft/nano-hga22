/**
 * @file HgaDecoder.h
 * @brief A soros EFR dekóder és a táviratellenőrző kezelése.
 */
#pragma once

#include "HgaFrameParser.h"
#include "HgaSerialDecoder.h"

/**
 * @brief Egy bitdöntés feldolgozásának eredménye.
 * @note NONE: nincs új bájt, BYTE: új bájt, TIME: új időpont;
 * debug módban BROADCAST_ADDRESS: felismert broadcast cím,
 * BROADCAST: érvényes broadcast keret.
 */
enum class HgaDecodeResult : uint8_t {
    NONE, // Nincs új bájt feldolgozva.
    BYTE, // Új bájt feldolgozva.
    TIME, // Új időpont feldolgozva.
#ifdef __DEBUG__
    BROADCAST_ADDRESS, // Felismert broadcast cím.
    BROADCAST, // Érvényes broadcast keret feldolgozása.
#endif
};

/**
 * @brief Egy soros dekóder és a hozzá tartozó táviratellenőrző.
 * @note A dekóder a bejövő biteket sorosan dolgozza fel, és a táviratellenőrző segítségével ellenőrzi a keretek épségét.
 */
class HgaDecoder {
  public:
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
    HgaDecodeResult push(bool bit, HgaTime &time, uint32_t now, uint8_t &byteValue);

    /** @brief Jelzi, hogy a bájt- és keretvétel szünetel-e. */
    bool idle(uint32_t now) const { return !serial_.receiving() && parser_.idle(now); }

#ifdef __DEBUG__
    /**
     * @brief Az utolsó feldolgozott érvényes broadcast keret adatmezője.
     * @return A broadcast keret adatmezőjének kezdőcíme.
     * @note Csak akkor érvényes, ha az utolsó feldolgozott keret érvényes broadcast keret volt.
     */
    const uint8_t *broadcastData() const { return parser_.broadcastData(); }
    /**
     * @brief Az aktuális broadcast keret adatmezőjének hossza.
     * @return A broadcast keret adatmezőjének hossza.
     * @note Címfelismeréskor és érvényes broadcast keret után használható.
     */
    uint8_t broadcastLength() const { return parser_.broadcastLength(); }
    /**
     * @brief Az aktuális broadcast keret vezérlőmezője.
     * @return A broadcast keret vezérlőmezője.
     * @note Címfelismeréskor és érvényes broadcast keret után használható.
     */
    uint8_t broadcastControl() const { return parser_.broadcastControl(); }
#endif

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
