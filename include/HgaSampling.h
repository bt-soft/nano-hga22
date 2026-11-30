
/**
 * @file HgaSampling.h
 * @brief Az ADC és az időzítők hardveres kezelése.
 */
#pragma once

#include "defines.h"
#ifdef __DEBUG__
#include <stdint.h>
#endif

class HgaReceiver;

/** @brief Az ADC és az időzítők hardveres kezelése. */
namespace HgaSampling {
void begin();                                             // Inicializálja az ADC-t és az időzítőket
void service(HgaReceiver &receiver);                      // Szolgáltatja az ADC mintákat a vevőnek
bool readVccInVolts(HgaReceiver &receiver, float &volts); // Vcc feszültség mérése voltban
#ifdef __DEBUG__
uint8_t takeQueuePeak();

enum class Phase : uint8_t { OTHER, SAMPLES, SNR, STATUS, TIME, DATE, DIAGNOSTICS, COUNT };
extern volatile Phase currentPhase;

class PhaseScope {
  public:
    explicit PhaseScope(Phase phase) : previous_(currentPhase) { currentPhase = phase; }
    ~PhaseScope() { currentPhase = previous_; }

  private:
    Phase previous_;
};
#endif
} // namespace HgaSampling
