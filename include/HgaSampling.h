
/**
 * @file HgaSampling.h
 * @brief Az ADC és az időzítők hardveres kezelése.
 */
#pragma once

class HgaReceiver;

/** @brief Az ADC és az időzítők hardveres kezelése. */
namespace HgaSampling {
void begin();                                             // Inicializálja az ADC-t és az időzítőket
void service(HgaReceiver &receiver);                      // Szolgáltatja az ADC mintákat a vevőnek
bool readVccInVolts(HgaReceiver &receiver, float &volts); // Vcc feszültség mérése voltban
} // namespace HgaSampling
