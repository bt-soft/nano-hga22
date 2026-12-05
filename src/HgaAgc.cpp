#include "HgaAgc.h"

void HgaAgc::applyGain(uint8_t index) {
    // A kimeneti latch mindig alacsony marad, a ki- és bekapcsolást csak az irányregiszter végzi.
    PORTD &= static_cast<uint8_t>(~HGA_AGC_PORT_D_MASK);
    PORTB &= static_cast<uint8_t>(~HGA_AGC_PORT_B_MASK);

    uint8_t outputsD = 0;
    if (index & 1) {
        outputsD |= _BV(PD2);
    }
    if (index & 2) {
        outputsD |= _BV(PD3);
    }
    uint8_t outputsB = (index & 4) ? _BV(PB0) : 0;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        DDRD = static_cast<uint8_t>((DDRD & ~HGA_AGC_PORT_D_MASK) | outputsD);
        DDRB = static_cast<uint8_t>((DDRB & ~HGA_AGC_PORT_B_MASK) | outputsB);
    }
}

void HgaAgc::noteValidFrame(uint32_t now) {
    if (hasValidFrame_ && static_cast<uint32_t>(now - lastValidFrameMs_) < HGA_AGC_FRAME_DEDUPE_MS) {
        return;
    }
    hasValidFrame_ = true;
    lastValidFrameMs_ = now;

    if (trialActive_) {
        if (++trialValidFrames_ >= HGA_AGC_TRIAL_VALID_FRAMES) {
            trialActive_ = false;
            knownGoodGain_ = index_;
            stableValidFrames_ = 0;
            probeCooldown_ = false;
        }
        return;
    }

    if (!knownGoodValid_ || knownGoodGain_ != index_) {
        knownGoodGain_ = index_;
        knownGoodValid_ = true;
        stableValidFrames_ = 0;
    }
    if (stableValidFrames_ < HGA_AGC_TRIAL_VALID_FRAMES) {
        ++stableValidFrames_;
    }
    if (stableValidFrames_ >= HGA_AGC_TRIAL_VALID_FRAMES && index_ > 0 && (!probeCooldown_ || static_cast<uint32_t>(now - probeFailedMs_) >= HGA_AGC_PROBE_RETRY_MS)) {
        probeRequested_ = true;
    }
}

bool HgaAgc::update(uint32_t tonePower, uint32_t now) {
    uint8_t clips = clipCount_;
    clipCount_ = 0;

    if (trialActive_ && static_cast<uint32_t>(now - trialStartedMs_) >= HGA_AGC_TRIAL_TIMEOUT_MS && clips < HGA_AGC_CLIP_LIMIT) {
        trialActive_ = false;
        probeRequested_ = false;
        probeCooldown_ = true;
        probeFailedMs_ = now;
        stableValidFrames_ = 0;
        lastValidFrameMs_ = now;
        return restoreKnownGoodGain();
    }

    // Váltás után kivárjuk a tranziens lecsengését; közben a mérések érvénytelenek.
    if (holdoff_ > 0) {
        --holdoff_;
        return false;
    }

    if (probeRequested_ && !trialActive_ && index_ > 0) {
        probeRequested_ = false;
        return decreaseGain(now);
    }

    // Az első érvényes mérés beállítja az átlagot, utána exponenciális átlagolás következik.
    if (!averageValid_) {
        average_ = static_cast<int32_t>(tonePower);
        averageValid_ = true;
    } else {
        average_ += (static_cast<int32_t>(tonePower) - average_) / HGA_AGC_AVERAGE_DIVISOR;
    }

    // Gyors támadás: túlvezérlés esetén azonnal csökkentjük az erősítést.
    if (clips >= HGA_AGC_CLIP_LIMIT) {
        loudTicks_ = 0;
        quietTicks_ = 0;
        return decreaseGain(now);
    }

    if (average_ > HGA_AGC_HIGH_ENERGY) {
        ++loudTicks_;
        quietTicks_ = 0;
    } else if (average_ < HGA_AGC_LOW_ENERGY && !knownGoodValid_) {
        ++quietTicks_;
        loudTicks_ = 0;
    } else {
        loudTicks_ = 0;
        quietTicks_ = 0;
    }

    // A csökkentés gyorsabb (0,6 s), a növelés lassabb (2 s).
    if (loudTicks_ >= HGA_AGC_LOUD_TICKS && index_ > 0) {
        return decreaseGain(now);
    }
    if (quietTicks_ >= HGA_AGC_QUIET_TICKS && index_ < HGA_AGC_MAX_GAIN_INDEX) {
        if (knownGoodValid_) {
            quietTicks_ = 0;
            return false;
        }
        return step(+1);
    }

    if (knownGoodValid_ && !trialActive_ && static_cast<uint32_t>(now - lastValidFrameMs_) >= HGA_AGC_FRAME_LOSS_TIMEOUT_MS) {
        lastValidFrameMs_ = now;
        stableValidFrames_ = 0;
        if (index_ < HGA_AGC_MAX_GAIN_INDEX) {
            knownGoodGain_ = static_cast<uint8_t>(index_ + 1);
            return step(+1);
        }
    }
    return false;
}

bool HgaAgc::step(int8_t delta) {
    index_ = static_cast<uint8_t>(index_ + delta);
    applyGain(index_);
    holdoff_ = HGA_AGC_HOLDOFF_TICKS;
    loudTicks_ = 0;
    quietTicks_ = 0;
    averageValid_ = false;
    return true;
}

bool HgaAgc::decreaseGain(uint32_t now) {
    if (index_ == 0 || !step(-1)) {
        return false;
    }
    if (knownGoodValid_ && index_ < knownGoodGain_) {
        trialActive_ = true;
        trialStartedMs_ = now;
        trialValidFrames_ = 0;
        stableValidFrames_ = 0;
    }
    return true;
}

bool HgaAgc::restoreKnownGoodGain() {
    if (!knownGoodValid_ || index_ == knownGoodGain_) {
        return false;
    }
    index_ = knownGoodGain_;
    applyGain(index_);
    holdoff_ = HGA_AGC_HOLDOFF_TICKS;
    loudTicks_ = 0;
    quietTicks_ = 0;
    averageValid_ = false;
    return true;
}
