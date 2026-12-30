#undef NDEBUG
#include <cassert>

#include "FightTracker.h"

int main()
{
    FightTracker tracker;
    /* a wipe with a short break out of combat is one fight */
    assert(!tracker.Update(0, true));
    tracker.OnBossHit("Cairn");
    assert(!tracker.Update(20000, true));
    assert(!tracker.Update(25000, false));
    assert(!tracker.Update(26000, true));
    assert(!tracker.Update(40000, true));
    assert(!tracker.Update(47000, false));
    const auto wipe = tracker.Update(48000, false);
    assert(wipe && !wipe->is_kill && wipe->boss == "Cairn" && wipe->end - wipe->start == 40000);

    /* a kill ends at the death of the boss, without waiting */
    assert(!tracker.Update(100000, true));
    tracker.OnBossHit("Cairn");
    tracker.OnBossDeath("Deimos", 105000);
    tracker.OnBossDeath("Cairn", 110000);
    assert(!tracker.Update(111000, true));
    const auto kill = tracker.Update(112000, false);
    assert(kill && kill->is_kill && kill->end - kill->start == 10000);

    /* short fights without a kill are dropped */
    assert(!tracker.Update(200000, true));
    assert(!tracker.Update(210000, false));
    assert(!tracker.current.has_value());
}
