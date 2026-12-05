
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
/** @brief Inicializálja az ADC-t és az időzítőket. */
void begin();                                             // Inicializálja az ADC-t és az időzítőket
/**
 * @brief Feldolgozza a várakozó ADC-mintákat.
 * @param receiver A mintákat fogadó vevő.
 */
void service(HgaReceiver &receiver);                      // Szolgáltatja az ADC mintákat a vevőnek
/**
 * @brief Megméri a Vcc tápfeszültséget.
 * @param receiver A mérés során kiszolgálandó vevő.
 * @param[out] volts A mért feszültség voltban, sikeres mérés esetén.
 * @return Igaz, ha a mérés sikerült.
 */
bool readVccInVolts(HgaReceiver &receiver, float &volts); // Vcc feszültség mérése voltban
#ifdef __DEBUG__
/** @brief Visszaadja és frissíti az ADC-sor csúcsértékét. */
uint8_t takeQueuePeak();

enum class Phase : uint8_t { OTHER, SAMPLES, SNR, STATUS, TIME, DATE, DIAGNOSTICS, COUNT };
extern volatile Phase currentPhase;

class PhaseScope {
  public:
    /**
     * @brief A hatókör idejére beállítja a diagnosztikai fázist.
     * @param phase Az új fázis.
     */
    explicit PhaseScope(Phase phase) : previous_(currentPhase) { currentPhase = phase; }
    /** @brief Visszaállítja a korábbi diagnosztikai fázist. */
    ~PhaseScope() { currentPhase = previous_; }

  private:
    Phase previous_;
};
#endif
} // namespace HgaSampling
