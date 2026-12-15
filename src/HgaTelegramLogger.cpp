/**
 * @file HgaTelegramLogger.cpp
 * @brief A táviratok nem blokkoló, kis blokkokban történő naplózása.
 */
#include "HgaTelegramLogger.h"

#if HGA_TELEGRAM_LOG
#include <Arduino.h>

namespace HgaTelegramLogger {
namespace {

enum class FrameKind : uint8_t { VARIABLE, FIXED, ACK };
enum class FrameType : uint8_t { UNKNOWN, TIME, TIME_CANDIDATE, BROADCAST, FIXED, ACK };

constexpr uint8_t chunkCapacity = 8;
uint8_t chunk[chunkCapacity];
uint8_t chunkSize = 0;
uint16_t chunkOffset = 0;
uint8_t pending[chunkCapacity];
uint8_t pendingSize = 0;
uint8_t pendingIndex = 0;
uint16_t pendingOffset = 0;

FrameKind kind;
FrameKind loggedKind;
FrameType loggedType;
uint16_t used = 0;
uint16_t expected = 0;
uint8_t length = 0;
uint8_t checksum = 0;
uint8_t receivedChecksum = 0;
uint8_t address1 = 0;
uint8_t address2 = 0;
uint8_t stop = 0;
uint32_t lastByteMs = 0;
bool active = false;
bool confirmed = false;
bool recording = false;
bool truncated = false;
bool headerPending = false;
bool typePending = false;
bool typeShown = false;
uint16_t dropped = 0;

FrameType completedType;
bool completedChecksumOk = false;
bool completedStopOk = false;
bool completedAborted = false;
bool completedTruncated = false;
ResetReason completedResetReason = ResetReason::OTHER;
bool completedChecksumPresent = false;
bool completedStopPresent = false;
bool completedAddressPresent = false;
uint8_t completedChecksum = 0;
uint8_t completedStop = 0;
uint16_t completedChecksumOffset = 0;
uint8_t statusStep = 0;

/**
 * @brief A dropped számláló növelése, ha nem érte el a maximális értéket.
 */
void countDropped() {
    if (dropped != UINT16_MAX) {
        ++dropped;
    }
}

/**
 * @brief A keret megerősítése.
 *
 * Ha a felvétel folyamatban van, akkor a headerPending flag-et állítja.
 * Ha nincs felvétel, akkor növeli a dropped számlálót.
 */
void confirm() {
    confirmed = true;
    if (recording) {
        loggedKind = kind;
        if (kind == FrameKind::FIXED) {
            loggedType = FrameType::FIXED;
        }
        headerPending = true;
    } else {
        countDropped();
    }
}

/**
 * @brief A chunk kiürítése a pending bufferbe.
 *
 * Ha a chunk üres vagy a felvétel megszakadt, akkor csak törli a chunkot.
 * Ha van már pending adat, akkor a chunkot megszakítottnak jelzi és növeli a dropped számlálót.
 */
void flushChunk() {
    if (!recording || truncated || chunkSize == 0) {
        chunkSize = 0;
        return;
    }
    if (pendingSize != 0) {
        truncated = true;
        countDropped();
        chunkSize = 0;
        return;
    }
    for (uint8_t i = 0; i < chunkSize; ++i) {
        pending[i] = chunk[i];
    }
    pendingOffset = chunkOffset;
    pendingSize = chunkSize;
    pendingIndex = 0;
    chunkSize = 0;
}

/**
 * @brief Új bájt hozzáadása a táviratnaplóhoz.
 *
 * @param b A hozzáadni kívánt bájt.
 */
void append(uint8_t b) {
    if (!recording || truncated) {
        return;
    }
    if (chunkSize == 0) {
        chunkOffset = used;
    }
    chunk[chunkSize++] = b;
    if (chunkSize == chunkCapacity) {
        flushChunk();
    }
}

/**
 * @brief A táviratnapló keret feldolgozásának befejezése.
 *
 * @param validTime A keret érvényes időt jelző flag.
 * @param aborted A keret megszakítását jelző flag.
 */
void finish(bool validTime, bool aborted, ResetReason reason) {
    if (confirmed && recording) {
        flushChunk();
        completedAborted = aborted;
        completedResetReason = reason;
        completedTruncated = truncated;
        completedChecksumOk = checksum == receivedChecksum;
        completedStopOk = stop == 0x16;
        completedChecksumOffset = kind == FrameKind::VARIABLE ? static_cast<uint16_t>(length) + 4 : 4;
        completedChecksumPresent = kind != FrameKind::ACK && used > completedChecksumOffset;
        completedStopPresent = kind != FrameKind::ACK && used > completedChecksumOffset + 1;
        completedAddressPresent = kind != FrameKind::VARIABLE || used >= 7;
        completedChecksum = receivedChecksum;
        completedStop = stop;
        if (kind == FrameKind::ACK) {
            completedType = FrameType::ACK;
        } else if (kind == FrameKind::FIXED) {
            completedType = FrameType::FIXED;
        } else if (validTime) {
            completedType = FrameType::TIME;
        } else if (used >= 7 && length == 10 && address1 == 0 && address2 == 0) {
            completedType = FrameType::TIME_CANDIDATE;
        } else if (used >= 7 && address1 == 0xFF && address2 == 0xFF) {
            completedType = FrameType::BROADCAST;
        } else {
            completedType = FrameType::UNKNOWN;
        }
        statusStep = 1;
    }
    active = false;
    chunkSize = 0;
}

/**
 * @brief A táviratnapló új keret feldolgozásának indítása.
 *
 * @param b A keret első bájtja.
 */
void start(uint8_t b) {
    active = true;
    confirmed = false;
    recording = !headerPending && pendingSize == 0 && statusStep == 0;
    if (recording) {
        typePending = false;
        typeShown = false;
    }
    truncated = false;
    used = 0;
    expected = 0;
    length = 0;
    checksum = 0;
    receivedChecksum = 0;
    address1 = 0;
    address2 = 0;
    stop = 0;
    chunkSize = 0;
    kind = b == 0x68 ? FrameKind::VARIABLE : b == 0x10 ? FrameKind::FIXED : FrameKind::ACK;
    append(b);
    ++used;
    if (kind == FrameKind::FIXED) {
        expected = 6;
        confirm();
    } else if (kind == FrameKind::ACK) {
        expected = 1;
        confirm();
        finish(false, false, ResetReason::OTHER);
    }
}

/**
 * @brief Ellenőrzi, hogy a bájt a keret kezdő bájtja-e.
 *
 * @param b A vizsgálandó bájt.
 * @return true, ha a bájt a keret kezdő bájtja, különben false.
 */
bool isStart(uint8_t b) { return b == 0x68 || b == 0x10 || b == 0xE5; }

/**
 * @brief Hexadecimális számjegy karakterré alakítása.
 *
 * @param value A konvertálandó érték (0-15).
 * @return A megfelelő hexadecimális karakter ('0'-'9', 'A'-'F').
 */
char hexDigit(uint8_t value) { return value < 10 ? '0' + value : 'A' + value - 10; }

void printHex(uint8_t value) {
    Serial.print(F("0x"));
    Serial.write(hexDigit(value >> 4));
    Serial.write(hexDigit(value & 0x0F));
}

void printOffset(uint16_t offset) {
    if (offset < 100) {
        Serial.write('0');
    }
    if (offset < 10) {
        Serial.write('0');
    }
    Serial.print(offset);
    Serial.print(F(": "));
}

void printType(FrameType type) {
    Serial.print(F("Típus: "));
    switch (type) {
        case FrameType::TIME:
        case FrameType::TIME_CANDIDATE:
            Serial.println(F("időtávirat"));
            break;
        case FrameType::BROADCAST:
            Serial.println(F("broadcast"));
            break;
        case FrameType::FIXED:
            Serial.println(F("rövid keret"));
            break;
        case FrameType::ACK:
            Serial.println(F("nyugta"));
            break;
        case FrameType::UNKNOWN:
            Serial.println(F("user data"));
            break;
    }
}

} // namespace

void reset(ResetReason reason) {
    if (active) {
        finish(false, true, reason);
    }
}

bool receiving() { return active; }

/**
 * @brief Új bájt feldolgozása a táviratnaplóhoz.
 *
 * @param b A beolvasott bájt.
 * @param validTime A bájt érvényes időt jelző flag.
 * @param now Az aktuális idő milliszekundumban.
 */
void push(uint8_t b, bool validTime, uint32_t now) {
    if (active && now - lastByteMs >= 2000UL) {
        reset(ResetReason::TIMEOUT);
    }
    lastByteMs = now;
    if (!active) {
        if (isStart(b)) {
            start(b);
        }
        return;
    }

    if (kind == FrameKind::VARIABLE) {
        if ((used == 1 && b < 3) || (used == 2 && b != length) || (used == 3 && b != 0x68)) {
            active = false;
            chunkSize = 0;
            if (isStart(b)) {
                start(b);
            }
            return;
        }
        if (used == 1) {
            length = b;
            expected = static_cast<uint16_t>(length) + 6;
        } else if (used == 3) {
            confirm();
        } else if (used >= 4 && used < static_cast<uint16_t>(length) + 4) {
            checksum += b;
            if (used == 5) {
                address1 = b;
            } else if (used == 6) {
                address2 = b;
                if (recording) {
                    if (length == 10 && address1 == 0 && address2 == 0) {
                        loggedType = FrameType::TIME;
                    } else if (address1 == 0xFF && address2 == 0xFF) {
                        loggedType = FrameType::BROADCAST;
                    } else {
                        loggedType = FrameType::UNKNOWN;
                    }
                }
            }
        } else if (used == static_cast<uint16_t>(length) + 4) {
            receivedChecksum = b;
        } else if (used == static_cast<uint16_t>(length) + 5) {
            stop = b;
        }
    } else {
        if (used <= 3) {
            checksum += b;
        } else if (used == 4) {
            receivedChecksum = b;
        } else if (used == 5) {
            stop = b;
        }
    }

    if ((kind == FrameKind::VARIABLE && used < static_cast<uint16_t>(length) + 4)
        || (kind == FrameKind::FIXED && used < 4)) {
        append(b);
        // Az adatmező saját blokkban kezdődik, nem a fejléc végén.
        if (kind == FrameKind::VARIABLE && used == 6) {
            flushChunk();
        }
    }
    ++used;
    if (used == expected) {
        finish(validTime, false, ResetReason::OTHER);
    }
}

/**
 * @brief A táviratnapló frissítése.
 *
 * Kiírja a soros porton a táviratok hexadecimális és ASCII formátumát.
 * Ellenőrzi az aktív keret időkorlátját és a soros port írási képességét.
 */
void service() {
    if (active && millis() - lastByteMs >= 2000UL) {
        reset(ResetReason::TIMEOUT);
    }
    if (Serial.availableForWrite() < 50) {
        return;
    }
    if (headerPending) {
        Serial.println(F("--- Távirat ---"));
        headerPending = false;
    } else if (typePending) {
        printType(loggedType);
        typePending = false;
        typeShown = true;
    } else if (pendingSize != 0) {
        uint16_t offset = pendingOffset + pendingIndex;
        uint8_t b = pending[pendingIndex];
        printOffset(offset);
        if (loggedKind == FrameKind::ACK) {
            Serial.print(F("Nyugta: "));
            printHex(b);
            Serial.println();
            ++pendingIndex;
        } else if (offset == 0) {
            Serial.print(F("Start: "));
            printHex(b);
            Serial.println();
            ++pendingIndex;
        } else if (loggedKind == FrameKind::VARIABLE && (offset == 1 || offset == 2)) {
            Serial.print(offset == 1 ? F("Hossz (L): ") : F("Hossz (L) ismétlése: "));
            printHex(b);
            Serial.print(F(" ("));
            Serial.print(b);
            Serial.println(F(")"));
            ++pendingIndex;
        } else if (loggedKind == FrameKind::VARIABLE && offset == 3) {
            Serial.print(F("Start ismétlése: "));
            printHex(b);
            Serial.println();
            ++pendingIndex;
        } else if ((loggedKind == FrameKind::VARIABLE && offset == 4)
                   || (loggedKind == FrameKind::FIXED && offset == 1)) {
            Serial.print(F("Vezérlő: "));
            printHex(b);
            if (loggedKind == FrameKind::VARIABLE) {
                Serial.print(F(", táviratszám: "));
                Serial.print(b >> 4);
            }
            Serial.println();
            ++pendingIndex;
        } else if ((loggedKind == FrameKind::VARIABLE && (offset == 5 || offset == 6))
                   || (loggedKind == FrameKind::FIXED && (offset == 2 || offset == 3))) {
            bool firstAddress = offset == (loggedKind == FrameKind::VARIABLE ? 5 : 2);
            Serial.print(firstAddress ? F("A1 cím: ") : F("A2 cím: "));
            printHex(b);
            Serial.println();
            ++pendingIndex;
            if (!firstAddress) {
                typePending = true;
            }
        } else {
            uint8_t first = pendingIndex;
            while (pendingIndex < pendingSize) {
                b = pending[pendingIndex++];
                Serial.write(hexDigit(b >> 4));
                Serial.write(hexDigit(b & 0x0F));
                Serial.write(' ');
            }
            Serial.print(F("|"));
            for (uint8_t i = first; i < pendingSize; ++i) {
                b = pending[i];
                Serial.write(b >= 0x20 && b <= 0x7E ? b : '.');
            }
            Serial.println(F("|"));
        }
        if (pendingIndex == pendingSize) {
            pendingSize = 0;
        }
    } else if (statusStep == 1) {
        if (!typeShown) {
            if (completedAddressPresent) {
                printType(completedType);
            } else {
                Serial.println(F("Típus: nem állapítható meg"));
            }
        } else if (completedType == FrameType::TIME_CANDIDATE && !completedAborted) {
            Serial.println(F("Időkeret: érvénytelen"));
        }
        statusStep = 2;
    } else if (statusStep == 2) {
        if (completedType != FrameType::ACK) {
            printOffset(completedChecksumOffset);
            Serial.print(F("Ellenőrzőösszeg: "));
            if (completedChecksumPresent) {
                printHex(completedChecksum);
                Serial.println(completedChecksumOk ? F(" (OK)") : F(" (HIBÁS)"));
            } else {
                Serial.println(F("nem érkezett meg"));
            }
        }
        statusStep = 3;
    } else if (statusStep == 3) {
        if (completedType != FrameType::ACK) {
            printOffset(completedChecksumOffset + 1);
            Serial.print(F("Záró bájt: "));
            if (completedStopPresent) {
                printHex(completedStop);
                Serial.println(completedStopOk ? F(" (OK)") : F(" (HIBÁS)"));
            } else {
                Serial.println(F("nem érkezett meg"));
            }
        }
        statusStep = 4;
    } else if (statusStep == 4) {
        if (completedAborted) {
            Serial.print(F("Keret: megszakadt, ok: "));
            switch (completedResetReason) {
                case ResetReason::TIMEOUT: Serial.println(F("bájtszünet")); break;
                case ResetReason::WEAK_SIGNAL: Serial.println(F("gyenge jel")); break;
                case ResetReason::SAMPLE_OVERFLOW: Serial.println(F("mintavesztés")); break;
                case ResetReason::AUTO_TUNING: Serial.println(F("hangolás")); break;
                case ResetReason::VCC_MEASUREMENT: Serial.println(F("Vcc-mérés")); break;
                case ResetReason::OTHER: Serial.println(F("vevő visszaállítása")); break;
            }
        }
        statusStep = 5;
    } else if (statusStep == 5) {
        if (completedTruncated) {
            Serial.println(F("A távirat naplója hiányos!"));
        }
        statusStep = 0;
    } else if (dropped != 0) {
        Serial.print(F("Elveszett táviratnapló: "));
        Serial.println(dropped);
        dropped = 0;
    }
}
} // namespace HgaTelegramLogger
#endif
