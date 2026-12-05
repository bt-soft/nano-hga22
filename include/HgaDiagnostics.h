/**
 * @file HgaDiagnostics.h
 * @brief A vételi diagnosztika gyűjtése és nem blokkoló soros port kiírása.
 */
#pragma once

#include "defines.h"

#ifdef __DEBUG__
#include <stdint.h>

#include "HgaDecoder.h"
#include "HgaSampling.h"

/**
 * @brief A vételi diagnosztika gyűjtése és nem blokkoló soros kiírása.
 */
namespace HgaDiagnostics {
/** @brief Inicializálja a diagnosztikai adatgyűjtést. */
void begin();
/** @brief Rögzíti az ADC-minta értékét. @param value Az ADC-minta. */
void sample(uint8_t value);
/**
 * @brief Rögzíti a célfrekvenciák energiáját.
 * @param low Az alsó frekvencia energiája.
 * @param high A felső frekvencia energiája.
 */
void energy(int32_t low, int32_t high);
/** @brief Rögzíti az ablak váltakozó energiáját. @param value A mért energia. */
void acEnergy(uint32_t value);
/**
 * @brief Rögzíti az AGC állapotát.
 * @param gainIndex Az erősítési fokozat.
 * @param averageEnergy A simított célhangenergia.
 * @param changed Igaz, ha megváltozott az erősítés.
 */
void agc(uint8_t gainIndex, uint32_t averageEnergy, bool changed);
/**
 * @brief Rögzíti a mintavételi túlfutást.
 * @param queueFull Igaz, ha a mintasor megtelt.
 * @param adcBusy Igaz, ha az ADC még foglalt volt.
 * @param fullPhase A sor megtelésekor aktív fázis.
 */
void overflow(bool queueFull, bool adcBusy, HgaSampling::Phase fullPhase);
/**
 * @brief Rögzíti egy dekóder eredményét.
 * @param kind A dekóder típusa.
 * @param result A dekódolás eredménye.
 * @param byteValue Az elfogadott bájt.
 */
void decoded(HgaDecoderKind kind, HgaDecodeResult result, uint8_t byteValue);
/**
 * @brief Ütemezetten kiírja a diagnosztikai adatokat.
 * @param now Az aktuális idő milliszekundumban.
 * @param carrier A vivőjel állapota.
 * @param lowFrequency Az alsó frekvencia Hz-ben.
 * @param tuningAttempted Történt-e hangolási kísérlet.
 * @param tuningConfirmed Igazolt-e a hangolás.
 * @param tuningSearching Folyamatban van-e a hangolási keresés.
 */
void service(uint32_t now, bool carrier, uint16_t lowFrequency, bool tuningAttempted, bool tuningConfirmed, bool tuningSearching);
} // namespace HgaDiagnostics
#endif
