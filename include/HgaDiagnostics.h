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
void begin();
void sample(uint8_t value);
void energy(int32_t low, int32_t high);
void acEnergy(uint32_t value);
void agc(uint8_t gainIndex, uint32_t averageEnergy, bool changed);
void overflow(bool queueFull, bool adcBusy, HgaSampling::Phase fullPhase);
void decoded(HgaDecoderKind kind, HgaDecodeResult result, uint8_t byteValue);
void service(uint32_t now, bool carrier, uint16_t lowFrequency, bool tuningAttempted, bool tuningConfirmed, bool tuningSearching);
} // namespace HgaDiagnostics
#endif
