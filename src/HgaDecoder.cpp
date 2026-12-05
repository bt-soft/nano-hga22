/**
 * @file HgaDecoder.cpp
 * @brief A soros EFR dekóderek és a táviratellenőrző kezelése.
 */
#include "HgaDecoder.h"

/**
 * @brief A dekóder bemeneti bitjeit dolgozza fel és frissíti az időzítést és a bájtértéket.
 */
HgaDecodeResult HgaDecoder::push(bool bit, HgaTime &time, uint32_t now, uint8_t &byteValue) {
    if (!serial_.push(bit, byteValue))
        return HgaDecodeResult::NONE;
    return parser_.push(byteValue, time, now) ? HgaDecodeResult::TIME : HgaDecodeResult::BYTE;
}
