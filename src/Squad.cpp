#include <algorithm>
#include <map>
#include <mutex>

#include "Shared.h"
#include "Squad.h"

namespace
{
    std::mutex mutex;
    std::map<std::string, SquadMember> squad;
}

namespace Squad
{
    void MemberJoined(const SquadMember &member)
    {
        MemberUpdated(member);
    }

    void MemberUpdated(const SquadMember &member)
    {
        if (member.account_name.empty())
            return;

        std::lock_guard<std::mutex> lock(mutex);
        squad.insert_or_assign(member.account_name, member);
    }

    void MemberLeft(const std::string &account_name)
    {
        std::lock_guard<std::mutex> lock(mutex);
        squad.erase(account_name);
    }

    void Tick()
    {
        const auto *rtapi = Globals::RTAPIData;
        if (rtapi != nullptr && rtapi->GameBuild != 0 && rtapi->GroupType != RTAPI::EGroupType::None && rtapi->GroupMemberCount > 0)
            return;

        std::lock_guard<std::mutex> lock(mutex);
        squad.clear();
    }

    std::vector<SquadMember> CurrentSquad()
    {
        std::lock_guard<std::mutex> lock(mutex);

        std::vector<SquadMember> members;
        members.reserve(squad.size());
        for (const auto &entry : squad)
            members.push_back(entry.second);

        std::sort(members.begin(), members.end(), [](const auto &lhs, const auto &rhs)
                  {
                      if (lhs.subgroup != rhs.subgroup)
                          return lhs.subgroup < rhs.subgroup;
                      return lhs.account_name < rhs.account_name; });

        return members;
    }
}
