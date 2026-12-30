#pragma once

#include <string>
#include <vector>

#include "Types.h"

/* A best-effort view of the squad or party the player is in, built from the RTAPI group member events. */
namespace Squad
{
    void MemberJoined(const SquadMember &member);
    void MemberUpdated(const SquadMember &member);
    void MemberLeft(const std::string &account_name);
    /* Forgets everybody after leaving the group. Call once per frame. */
    void Tick();

    std::vector<SquadMember> CurrentSquad();
}
