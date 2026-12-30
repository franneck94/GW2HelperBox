#pragma once

#include <optional>
#include <string>
#include <vector>

#include "imgui.h"

/* A wheel of fortune */
class Wheel
{
public:
    struct Entry
    {
        std::string name;
        ImVec4 color;

        bool operator==(const Entry &other) const { return name == other.name; }
    };

    /* Forgets the result if there are other entries than before. */
    void SetEntries(std::vector<Entry> new_entries);

    bool IsEmpty() const { return entries.empty(); }
    size_t Size() const { return entries.size(); }
    bool IsSpinning() const { return winner.has_value() && ImGui::GetTime() < start_time + duration; }
    /* nullptr until it has stopped */
    const Entry *Result() const { return winner.has_value() && !IsSpinning() ? &entries[*winner] : nullptr; }

    const std::string &NameOf(const size_t index) const { return entries[index].name; }

    void SpinTo(size_t index, double seconds);
    /* true if the respin button in the middle was clicked */
    bool Draw(float radius, bool can_respin) const;

private:
    float segment_angle() const;
    float angle() const;
    void draw_segment(ImDrawList *draw_list, const ImVec2 &center, float radius, size_t index, float rotation) const;
    void draw_name(ImDrawList *draw_list, const ImVec2 &center, float radius, size_t index, float middle, bool is_loser) const;

    std::vector<Entry> entries;
    std::optional<size_t> winner;
    float start_angle = 0.0f;
    float end_angle = 0.0f;
    double start_time = 0.0;
    double duration = 0.0;
};
