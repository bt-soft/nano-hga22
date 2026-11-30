/**
 * @file HgaDisplay.h
 * @brief A Nokia 5110-eskijelző inicializálása és frissítése.
 */
#pragma once

#include <stdint.h>

class HgaReceiver;

/**
 * @brief A Nokia kijelző inicializálása és frissítése.
 */
namespace HgaDisplay {
/**
 * @brief Inicializálja a Nokia kijelzőt.
 */
void begin();

/**
 * @brief Frissíti a kijelzőt a jelenlegi állapot alapján.
 * @param now A jelenlegi időpont.
 * @param receiver A vevő példánya.
 * @param vccVolts A tápfeszültség értéke voltokban.
 * @param vccValid A tápfeszültség érvényessége.
 */
void draw(uint32_t now, HgaReceiver &receiver, float vccVolts, bool vccValid);
} // namespace HgaDisplay
