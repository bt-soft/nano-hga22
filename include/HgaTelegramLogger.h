/**
 * @file HgaTelegramLogger.h
 * @brief A dekódolt táviratok hexadecimális és ASCII naplózása.
 */
#pragma once

#include "defines.h"

#if HGA_TELEGRAM_LOG
#include <stdint.h>

namespace HgaTelegramLogger {
enum class ResetReason : uint8_t { OTHER, TIMEOUT, WEAK_SIGNAL, SAMPLE_OVERFLOW, AUTO_TUNING, VCC_MEASUREMENT };
void push(uint8_t byteValue, bool validTime, uint32_t now);
void reset(ResetReason reason);
bool receiving();
void service();
}
#endif
