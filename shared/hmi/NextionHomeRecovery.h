#pragma once

#include <stdint.h>

// One bounded, non-blocking Home restoration transaction. Sending a UART
// page command is not proof that the HMI executed its load script.
class NextionHomeRecovery {
public:
    enum class Reason : uint8_t { None, Boot, Motion };
    enum class Action : uint8_t { None, Reload, Expired };
    static constexpr uint8_t MaxAttempts = 8U;
    static constexpr uint32_t RetryMs = 1500U;
    // The physical 3.5-inch panel can take several hundred milliseconds
    // before its native wup Home emits HomeSync. Let it finish first.
    static constexpr uint32_t MotionSettleMs = RetryMs;

    void start(Reason reason, uint32_t now) {
        reason_ = reason;
        attempts_ = 0U;
        lastAttemptMs_ = now;
    }

    void reset() { start(Reason::None, 0U); }
    bool pending() const { return reason_ != Reason::None; }
    bool motion() const { return reason_ == Reason::Motion; }
    uint8_t attempts() const { return attempts_; }

    Action advance(uint32_t now) {
        if (!pending()) return Action::None;
        const uint32_t interval = attempts_ != 0U ? RetryMs :
            (motion() ? MotionSettleMs : 0U);
        if (uint32_t(now - lastAttemptMs_) < interval) return Action::None;
        if (attempts_ >= MaxAttempts) {
            reset();
            return Action::Expired;
        }
        ++attempts_;
        lastAttemptMs_ = now;
        return Action::Reload;
    }

private:
    Reason reason_ = Reason::None;
    uint8_t attempts_ = 0U;
    uint32_t lastAttemptMs_ = 0U;
};
