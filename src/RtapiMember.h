#pragma once

#include <cstring>
#include <string>

#include "rtapi/RTAPI.hpp"

#include "Types.h"

inline SquadMember ToSquadMember(const RTAPI::GroupMember *member)
{
    const auto read_name = [](const char *name, size_t capacity)
    {
        return std::string(name, strnlen_s(name, capacity));
    };

    return SquadMember{
        read_name(member->AccountName, sizeof(member->AccountName)),
        read_name(member->CharacterName, sizeof(member->CharacterName)),
        static_cast<int>(member->Subgroup),
        member->IsSelf != 0,
        member->IsCommander != 0,
        member->IsLieutenant != 0,
        member->IsInInstance != 0,
    };
}
