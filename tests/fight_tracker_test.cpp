#undef NDEBUG
#include <cassert>

#include "FightTracker.h"
#include "TierText.h"

int main()
{
    /* a copied tier list, also without the stars */
    const auto pasted = TierText::Parse("**Spec Tier List**\n**S:** Reaper, Old Lion's Court\r\nB: Weaver, Reaper\nnonsense");
    assert(pasted.size() == 2 && pasted.at("S").size() == 2 && pasted.at("S")[1] == "Old Lion's Court");
    assert(pasted.at("B").size() == 1 && pasted.at("B")[0] == "Weaver");

    const std::int64_t ends[] = {1000, 1300, 1400};
    assert(FightTracker::Closest(ends, 1310) == 1 && FightTracker::Closest(ends, 1390) == 2);
    assert(!FightTracker::Closest(ends, 1121) && !FightTracker::Closest({}, 1000));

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
