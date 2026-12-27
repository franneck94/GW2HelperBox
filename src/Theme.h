#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "imgui.h"

namespace Theme
{
    inline const auto GOLD_COLOR = ImVec4(1.0f, 0.82f, 0.36f, 1.0f);
    inline const auto SILVER_COLOR = ImVec4(0.76f, 0.79f, 0.84f, 1.0f);
    inline const auto COPPER_COLOR = ImVec4(0.87f, 0.55f, 0.36f, 1.0f);
    inline const auto MUTED_TEXT_COLOR = ImVec4(0.55f, 0.58f, 0.64f, 1.0f);
    inline const auto WARNING_TEXT_COLOR = ImVec4(0.96f, 0.47f, 0.43f, 1.0f);
    inline const auto OUTDATED_SECTION_COLOR = ImVec4(0.42f, 0.19f, 0.18f, 1.0f);
    inline const auto CURRENT_SECTION_COLOR = ImVec4(0.16f, 0.34f, 0.26f, 1.0f);

    inline constexpr auto DEFAULT_NAME = "Gold";
    inline constexpr auto MIN_FONT_SIZE_PERCENT = 70;
    inline constexpr auto MAX_FONT_SIZE_PERCENT = 200;

    std::vector<const char *> Names();
    /* The color of headings in the active theme. */
    const ImVec4 &AccentColor();
    /* The color of the item borders in the game, neutral for unknown rarities. */
    ImVec4 RarityColor(std::string_view rarity);
    /* A size in pixels, adapted to the font size of the addon. */
    float Scaled(float pixels);

    /* A value between both colors, 0 is the first one. */
    ImVec4 Mix(const ImVec4 &from, const ImVec4 &to, float amount);
    /* Gets closer to the target in each frame. It begins with the start value if the key was not used in the previous frame. */
    float Animate(ImGuiID key, float target, float start = 0.0f);

    /* Like the ones of ImGui, but the colors fade when the mouse enters or leaves them. */
    bool Button(const char *label, const ImVec2 &size = ImVec2(0.0f, 0.0f));
    bool SmallButton(const char *label);
    bool Checkbox(const char *label, bool *value);
    bool RadioButton(const char *label, bool is_active);
    bool Combo(const char *label, int *index, const char *items);
    bool Combo(const char *label, int *index, const char *const items[], int count);
    bool BeginCombo(const char *label, const char *preview, ImGuiComboFlags flags = 0);
    bool CollapsingHeader(const char *label, ImGuiTreeNodeFlags flags = 0);
    /* A line slides to the active tab. */
    bool BeginTabItem(const char *label, ImGuiTabItemFlags flags = 0);

    /* The font size of the addon. It is only active during the lifetime of this object, as all addons share one font. */
    class FontScale
    {
    public:
        explicit FontScale(int percent);
        ~FontScale();
        FontScale(const FontScale &) = delete;
        FontScale &operator=(const FontScale &) = delete;
    };

    /* The style of the addon window. It is only active during the lifetime of this object, as all addons share one ImGui style. */
    class Scope
    {
    public:
        explicit Scope(const std::string &name);
        ~Scope();
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;

    private:
        int color_count = 0;
        int var_count = 0;
    };

    /* Places items from left to right in one to three columns, depending on the window width. Each item is directly below the previous one of its column. */
    class ColumnLayout
    {
    public:
        ColumnLayout();
        void BeginItem();
        void EndItem();
        /* Continues below the longest column. */
        void End();
        float ItemWidth() const { return item_width; }

    private:
        ImVec2 start;
        float item_width = 0.0f;
        std::vector<float> column_ends;
        size_t next_column = 0;
    };

    void BeginCard(const char *title, const ImVec2 &size, ImGuiWindowFlags flags = 0);
    void EndCard();
    /* The height of a card with the given number of text lines and input rows, without the title. */
    float CardHeight(int text_lines, int frame_rows, float extra_height = 0.0f);

    /* Stores the height of the content since content_start for the next frame.
       ImGui skips the content of a card that is scrolled out of view, so the last height is kept then. */
    void MeasureCardContent(float content_start, float &content_height);

    /* A star in the size of the text, filled if it is active. Returns true when it is clicked. */
    bool StarButton(const char *id, bool active);

    /* A ring that fills up, with the numbers inside and the name below. As many next to each other as there is space for. */
    struct Progress
    {
        std::string name;
        int done = 0;
        int count = 0;
        ImVec4 color;
    };
    void ProgressRings(const std::vector<Progress> &rings);

    struct CoinStyle
    {
        std::optional<ImVec4> color; // of the numbers, by default each has the color of its coin
        bool with_sign = false;
        bool show_silver = true;
        bool show_copper = true;
    };

    /* An amount with coin icons, without leading zeros like in the game. */
    void CoinText(long long copper, const CoinStyle &style = {});
    /* A coin behind the last item. */
    void Coin(const ImVec4 &color);
    void DrawCoin(const ImVec2 &center, float radius, const ImVec4 &color);

    /* Green or red for a moment after the value of the key went up or down, to be used as background. */
    std::optional<ImU32> ChangeColor(ImGuiID key, long long value);
}
