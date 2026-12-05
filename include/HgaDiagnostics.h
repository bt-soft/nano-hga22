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
 * @param acEnergy Az ablak teljes váltakozó energiája.
 */
void energy(int32_t low, int32_t high, uint32_t acEnergy);
void agc(uint8_t gainIndex);
void overflow();
void decoded(HgaDecoderKind kind, HgaDecodeResult result);
void acceptedTime();
void service(uint32_t now, bool carrier, uint16_t lowFrequency, bool tuningAttempted, bool tuningConfirmed, bool tuningSearching);
} // namespace HgaDiagnostics
#endif
