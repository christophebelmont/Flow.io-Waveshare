#include "../../shared/hmi/NextionHomeRecovery.h"
#include <cassert>
#include <stdint.h>

int main()
{
    using Recovery = NextionHomeRecovery;
    using Reason = Recovery::Reason;
    using Action = Recovery::Action;
    Recovery recovery;
    assert(!recovery.pending());
    assert(recovery.advance(0) == Action::None);

    // Boot retains its immediate retry behaviour.
    recovery.start(Reason::Boot, 100);
    assert(recovery.advance(100) == Action::Reload);
    assert(recovery.attempts() == 1);
    recovery.reset(); // physical HomeSync
    assert(recovery.advance(1600) == Action::None);

    // Motion must work even if the UART sleep and wake reports are both
    // absent: no reported sleep or visible-page state participates.
    recovery.start(Reason::Motion, 1000);
    assert(recovery.motion());
    const uint32_t first = 1000 + Recovery::MotionSettleMs;
    assert(recovery.advance(first - 1) == Action::None);
    assert(recovery.advance(first) == Action::Reload);
    assert(recovery.advance(first + Recovery::RetryMs - 1) == Action::None);
    assert(recovery.advance(first + Recovery::RetryMs) == Action::Reload); // dropped confirmation
    recovery.reset(); // actual pageHome load confirmation
    assert(!recovery.pending());
    assert(recovery.advance(first + 2 * Recovery::RetryMs) == Action::None);

    // If native wake already loaded the page, no redundant command.
    recovery.start(Reason::Motion, 5000);
    // Hardware log: native HomeSync arrived 264 ms after sleep=0.
    // The old 150 ms fallback had already sent another page load.
    assert(recovery.advance(5264) == Action::None);
    recovery.reset();
    assert(recovery.advance(5000 + Recovery::MotionSettleMs) == Action::None);

    // Bound retries even with no display response; exercise millis wrap.
    uint32_t now = UINT32_MAX - 50U;
    recovery.start(Reason::Motion, now);
    now += Recovery::MotionSettleMs;
    for (uint8_t i = 0; i < Recovery::MaxAttempts; ++i) {
        assert(recovery.advance(now) == Action::Reload);
        now += Recovery::RetryMs;
    }
    assert(recovery.advance(now) == Action::Expired);
    assert(!recovery.pending());
    assert(recovery.advance(now + Recovery::RetryMs) == Action::None);
}
