#include <windows.h>

#include <shellapi.h>
#include <shlwapi.h>
#include <urlmon.h>
#include <wininet.h>

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "shlwapi.lib")

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <thread>
#include <vector>

#include "imgui.h"

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "API.h"
#include "Constants.h"
#include "Data.h"
#include "Render.h"
#include "RenderUI.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"

namespace
{
    static const std::string latest_backend_version = "4.4.0";
    static const std::string backend_url =
        "https://github.com/franneck94/Gw2TP/releases/download/" + latest_backend_version + "/GW2TP_Python.exe";

    static const std::string latest_forge_version = "2.0.0";
    static const std::string forge_url =
        "https://github.com/franneck94/GW2MysticForge/releases/download/" + latest_forge_version + "/GW2_Forge.exe";

    static const std::string latest_clicker_version = "2.0.0";
    static const std::string clicker_url =
        "https://github.com/franneck94/GW2_AutoClicker/releases/download/" + latest_clicker_version + "/GW2_AutoClicker.exe";

    std::vector<std::thread> download_threads;

    bool VersionIsLower(const std::string current_version, const std::string &latest_version)
    {
        return current_version < latest_version;
    }

    bool DownloadFile(const std::string &url, const std::filesystem::path &outputPath)
    {
        try
        {
            (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Started Downloading");

            const auto hr = URLDownloadToFileA(nullptr, url.c_str(), outputPath.string().c_str(), 0, nullptr);
            return SUCCEEDED(hr);
        }
        catch (...)
        {
            (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, "Downloading failed.");
            return false;
        }
    }

    bool ExtractZipFile(const std::filesystem::path &zipPath, const std::filesystem::path &extractPath)
    {
        try
        {
            (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Started Extracting");

            const auto psCommand = "powershell.exe -Command \"Expand-Archive -Path '" + zipPath.string() +
                                   "' -DestinationPath '" + extractPath.string() + "' -Force\"";

            STARTUPINFOA si = {sizeof(si)};
            PROCESS_INFORMATION pi = {};
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;

            if (CreateProcessA(nullptr,
                               const_cast<char *>(psCommand.c_str()),
                               nullptr,
                               nullptr,
                               FALSE,
                               0,
                               nullptr,
                               nullptr,
                               &si,
                               &pi))
            {
                (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Started extraction process.");
                WaitForSingleObject(pi.hProcess, 30000); // Wait max 30 seconds
                DWORD exitCode;
                GetExitCodeProcess(pi.hProcess, &exitCode);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);

                if (exitCode != 0)
                {
                    auto errorMsg = "Extraction failed with exit code: " + std::to_string(exitCode);
                    (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, errorMsg.c_str());
                }

                return exitCode == 0;
            }

            DWORD createProcessError = GetLastError();
            auto errorMsg = "Create Process Failed with error code: " + std::to_string(createProcessError);
            (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, errorMsg.c_str());
            return false;
        }
        catch (...)
        {
            (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, "Extraction failed.");
            return false;
        }
    }

    void DownloadAndExtractDataAsync(const std::filesystem::path &addonPath, const std::string &data_url, const std::string filename)
    {
        download_threads.emplace_back([addonPath, data_url, filename]()
                                      {
            try
            {
                const auto extract_path = addonPath / filename;
                (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Started Download Thread.");

                if (DownloadFile(data_url, extract_path))
                    Settings::Save(Globals::SettingsPath);
            }
            catch (...)
            {
                (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "DownloadAndExtractDataAsync failed.");
            }
        });
    }

    void DropFiles(const std::filesystem::path &path)
    {
        try
        {
            if (std::filesystem::exists(path) && std::filesystem::is_directory(path))
            {
                for (const auto &entry : std::filesystem::directory_iterator(path))
                {
                    if (entry.is_regular_file())
                    {
                        std::filesystem::remove(entry.path());
                    }
                }

                (void)Globals::APIDefs->Log(LOGL_INFO,
                                            Globals::ADDON_NAME,
                                            ("Removed old build files from " + path.string() + " directory").c_str());
            }
        }
        catch (const std::filesystem::filesystem_error &e)
        {
            auto errorMsg = "Error removing old builds from " + path.string() + " directory: " + std::string(e.what());
            (void)Globals::APIDefs->Log(LOGL_WARNING, Globals::ADDON_NAME, errorMsg.c_str());
        }
        catch (...)
        {
            (void)Globals::APIDefs->Log(
                LOGL_WARNING,
                Globals::ADDON_NAME,
                ("Unknown error while removing old builds from " + path.string() + " directory").c_str());
        }
    }

    constexpr auto CARD_LABEL_WIDTH_PX = 90.0f;

    void render_profit(const long long copper)
    {
        if (copper < 0)
            Theme::CoinText(copper, {.color = Theme::WARNING_TEXT_COLOR});
        else
            Theme::CoinText(copper);
    }

    /* The backend sends gold, silver and copper of a price as separate values, all of them are negative for a loss. */
    std::optional<long long> find_price(const Data &data, const std::string &request_id, const std::string &name)
    {
        const auto values = data.api_data.find(request_id);
        if (values == data.api_data.end())
            return std::nullopt;

        auto copper = 0LL;
        for (const auto &[suffix, factor] : {std::pair{"_g", 10000LL}, std::pair{"_s", 100LL}, std::pair{"_c", 1LL}})
        {
            const auto value = std::ranges::find(values->second, name + suffix, &std::pair<std::string, int>::first);
            if (value == values->second.end())
                return std::nullopt;
            copper += value->second * factor;
        }
        return copper;
    }

    void center_group_with_width(const float total_width)
    {
        ImGui::SetCursorPosX((ImGui::GetWindowContentRegionWidth() - total_width) * 0.5f);
    }
}

void RenderUI::start_executable(const std::string &exe_path, const std::string &args, bool show_cmd_window)
{
    try
    {
        std::string command = "cmd /k \"" + exe_path + "\"";

        if (!args.empty())
        {
            command += " " + args;
        }

        STARTUPINFOA si = {sizeof(si)};
        PROCESS_INFORMATION pi = {};
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = show_cmd_window ? SW_SHOWNORMAL : SW_HIDE;

        if (CreateProcessA(nullptr,
                           const_cast<char *>(command.c_str()),
                           nullptr,
                           nullptr,
                           FALSE,
                           0,
                           nullptr,
                           nullptr,
                           &si,
                           &pi))
        {
            (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, ("Started executable: " + exe_path).c_str());
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
        else
        {
            DWORD createProcessError = GetLastError();
            auto errorMsg = "Failed to start executable with error code: " + std::to_string(createProcessError);
            (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, errorMsg.c_str());
        }
    }
    catch (...)
    {
        (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, "Executable execution failed.");
    }
}

bool RenderUI::version_is_lower(const std::string current_version, const std::string &latest_version)
{
    return current_version < latest_version;
}

bool RenderUI::download_file(const std::string &url, const std::filesystem::path &outputPath)
{
    try
    {
        (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Started Downloading");

        if (std::filesystem::exists(outputPath))
        {
            (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, ("Deleting old file before download: " + outputPath.string()).c_str());
            std::filesystem::remove(outputPath);
        }

        const auto hr = URLDownloadToFileA(nullptr, url.c_str(), outputPath.string().c_str(), 0, nullptr);
        return SUCCEEDED(hr);
    }
    catch (...)
    {
        (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, "Downloading failed.");
        return false;
    }
}

bool RenderUI::extract_zip_file(const std::filesystem::path &zipPath, const std::filesystem::path &extractPath)
{
    try
    {
        (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Started Extracting");

        const auto psCommand = "powershell.exe -Command \"Expand-Archive -Path '" + zipPath.string() +
                               "' -DestinationPath '" + extractPath.string() + "' -Force\"";

        STARTUPINFOA si = {sizeof(si)};
        PROCESS_INFORMATION pi = {};
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;

        if (CreateProcessA(nullptr,
                           const_cast<char *>(psCommand.c_str()),
                           nullptr,
                           nullptr,
                           FALSE,
                           0,
                           nullptr,
                           nullptr,
                           &si,
                           &pi))
        {
            (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Started extraction process.");
            WaitForSingleObject(pi.hProcess, 30000);
            DWORD exitCode;
            GetExitCodeProcess(pi.hProcess, &exitCode);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);

            if (exitCode != 0)
            {
                auto errorMsg = "Extraction failed with exit code: " + std::to_string(exitCode);
                (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, errorMsg.c_str());
            }

            return exitCode == 0;
        }

        DWORD createProcessError = GetLastError();
        auto errorMsg = "Create Process Failed with error code: " + std::to_string(createProcessError);
            (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, errorMsg.c_str());
        return false;
    }
    catch (...)
    {
            (void)Globals::APIDefs->Log(LOGL_CRITICAL, Globals::ADDON_NAME, "Extraction failed.");
        return false;
    }
}

void RenderUI::download_and_extract_data_async(const std::filesystem::path &addonPath, const std::string &data_url, const std::string filename)
{
    download_threads.emplace_back([addonPath, data_url, filename]()
                                  {
        try
        {
            const auto extract_path = addonPath / filename;
                (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Started Download Thread.");
            const auto download_name = "Downloading: " + data_url + ".";
                (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, download_name.c_str());

            if (RenderUI::download_file(data_url, extract_path))
                Settings::Save(Globals::SettingsPath);
        }
        catch (...)
        {
                (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "DownloadAndExtractDataAsync failed.");
        }
    });
}

void RenderUI::shutdown_download_threads()
{
    for (auto &thread : download_threads)
    {
        if (thread.joinable())
            thread.join();
    }

    download_threads.clear();
}

void RenderUI::update_scripts(const std::filesystem::path &addonPath)
{
    download_and_extract_data_async(addonPath, forge_url, "GW2_Forge.exe");
    download_and_extract_data_async(addonPath, clicker_url, "GW2_AutoClicker.exe");
    download_and_extract_data_async(addonPath, backend_url, "GW2TP_Python.exe");
}

std::string RenderUI::get_clean_category_name(const std::string &input, bool skip_last_two)
{
    auto view = input | std::views::transform(
                            [newWord = true](char c) mutable
                            {
                                if (c == '_')
                                {
                                    newWord = true;
                                    return ' ';
                                }
                                if (newWord)
                                {
                                    newWord = false;
                                    return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                                }
                                return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                            });

    if (skip_last_two)
        return {view.begin(), view.end() - 2};
    else
        return {view.begin(), view.end()};
}

void RenderUI::open_url_in_browser(const std::string &url)
{
    if (!url.empty())
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void RenderUI::render_last_update(char *time_text, size_t buffer_size, const std::chrono::steady_clock::time_point &last_refresh_time)
{
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_refresh_time);

    int total_seconds = static_cast<int>(elapsed.count());
    int hours = total_seconds / 3600;
    int minutes = (total_seconds % 3600) / 60;
    int seconds = total_seconds % 60;

    if (minutes < 1)
        snprintf(time_text, buffer_size, "Last update: %d seconds ago", seconds);
    else if (hours > 0)
        snprintf(time_text, buffer_size, "Last update: %02d:%02d:%02d ago", hours, minutes, seconds);
    else
        snprintf(time_text, buffer_size, "Last update: %02d:%02d ago", minutes, seconds);
}

void RenderUI::render_table_header(const std::string &name, const std::string &url, bool raw_name)
{
    const auto transformed_name = raw_name ? name : get_clean_category_name(name, false);

    ImGui::TableSetupColumn(transformed_name.c_str(), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("##Gold", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(Render::NUMBER_COLUMN_WIDTH_PX));
    ImGui::TableSetupColumn("##Silver", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(Render::NUMBER_COLUMN_WIDTH_PX));
    ImGui::TableSetupColumn("##Copper", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(Render::NUMBER_COLUMN_WIDTH_PX));
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    auto star_hovered = false;
    for (auto column = 0; column < ImGui::TableGetColumnCount(); ++column)
    {
        ImGui::TableSetColumnIndex(column);
        if (column == 0 && !raw_name)
        {
            const auto is_favourite = Settings::FavouritePrices.contains(name);
            if (Theme::StarButton("##Favourite", is_favourite))
            {
                if (is_favourite)
                    Settings::FavouritePrices.erase(name);
                else
                    Settings::FavouritePrices.insert(name);
                Settings::Save(Globals::SettingsPath);
            }
            star_hovered = ImGui::IsItemHovered();
            if (star_hovered)
                ImGui::SetTooltip("%s", is_favourite ? "Remove from favourites" : "Add to favourites");
            ImGui::SameLine();
        }
        const auto position = ImGui::GetCursorScreenPos();
        ImGui::TableHeader(ImGui::TableGetColumnName(column));
        if (column > 0)
        {
            const ImVec4 coin_colors[] = {Theme::GOLD_COLOR, Theme::SILVER_COLOR, Theme::COPPER_COLOR};
            const auto radius = ImGui::GetFontSize() * 0.33f;
            Theme::DrawCoin(ImVec2(position.x + radius, position.y + ImGui::GetTextLineHeight() * 0.5f), radius, coin_colors[column - 1]);
        }
    }

    if (star_hovered || !ImGui::IsMouseDoubleClicked(0))
        return;

    for (auto column = 0; column < ImGui::TableGetColumnCount(); ++column)
    {
        if (!(ImGui::TableGetColumnFlags(column) & ImGuiTableColumnFlags_IsHovered))
            continue;

        if (!url.empty())
            open_url_in_browser(url);
        else
            ImGui::SetClipboardText(transformed_name.c_str());
    }
}

void RenderUI::render_profit_calculator(const float width)
{
    struct PriceInput
    {
        char gold[10] = "0";
        char silver[3] = "0";
        char copper[3] = "0";

        int total() const { return atoi(gold) * 10000 + atoi(silver) * 100 + atoi(copper); }
    };
    static PriceInput buy_price;
    static PriceInput sell_price;
    static auto profit_total = 0;

    const auto render_price_input = [](const char *label, PriceInput &price)
    {
        const auto render_coin_input = [](const char *id, char *text, const size_t size, const ImVec4 &color, const float input_width)
        {
            ImGui::SetNextItemWidth(Theme::Scaled(input_width));
            ImGui::InputText(id, text, size, ImGuiInputTextFlags_CharsDecimal);
            Theme::Coin(color);
        };

        ImGui::PushID(label);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(Theme::Scaled(CARD_LABEL_WIDTH_PX));
        render_coin_input("##gold", price.gold, sizeof(price.gold), Theme::GOLD_COLOR, 70.0f);
        ImGui::SameLine();
        render_coin_input("##silver", price.silver, sizeof(price.silver), Theme::SILVER_COLOR, 40.0f);
        ImGui::SameLine();
        render_coin_input("##copper", price.copper, sizeof(price.copper), Theme::COPPER_COLOR, 40.0f);
        ImGui::PopID();
    };

    Theme::BeginCard("Profit Calculator", ImVec2(width, Theme::CardHeight(2, 2)));
    render_price_input("Buy Price", buy_price);
    render_price_input("Sell Price", sell_price);

    if (ImGui::Button("Calculate"))
    {
        (void)Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Calculating profit...");
        profit_total = static_cast<int>(sell_price.total() * TAX_RATE - buy_price.total());
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("Profit:");
    ImGui::SameLine();
    render_profit(profit_total);
    Theme::EndCard();
}

void RenderUI::render_krait_materials_calculator(const Data &data, const float width, const bool side_by_side)
{
    // Per Krait item (any T5 mat), both share 15 T5 mats + 2 dowels + 1 inscription.
    // Shield: 10 Mithril Ingots, 4 Elder Wood Planks. Trident: 8 Mithril Ingots, 6 Elder Wood Planks.
    // 1 Mithril Ingot = 2 Mithril Ore, 1 Elder Wood Plank = 3 Elder Wood Log.
    const auto render_item = [&data, width](const char *title, const char *id, const char *price_request_id, int *num_items, int ingots_per, int planks_per)
    {
        const auto table_height = (ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2.0f) * 8.0f;
        Theme::BeginCard(title, ImVec2(width, Theme::CardHeight(2, 1, table_height + ImGui::GetStyle().ItemSpacing.y * 3.0f)));

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Amount");
        ImGui::SameLine(Theme::Scaled(CARD_LABEL_WIDTH_PX));
        ImGui::SetNextItemWidth(Theme::Scaled(120.0f));
        ImGui::InputInt((std::string("##") + id + "-amount").c_str(), num_items, 1, 10);

        if (*num_items < 0)
            *num_items = 0;

        const int count = *num_items;
        const int t5_mats = 15 * count;
        const int mithril_ingots = ingots_per * count;
        const int elder_wood_planks = planks_per * count;
        const int mithril_ore = 2 * mithril_ingots;
        const int elder_wood_logs = 3 * elder_wood_planks;
        const int dowels = 2 * count;
        const int inscriptions = 1 * count;

        ImGui::Spacing();

        const float table_width = ImGui::GetContentRegionAvail().x;
        if (ImGui::BeginTable((std::string("##") + id + "-table").c_str(), 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg, ImVec2(table_width, 0.0f)))
        {
            ImGui::TableSetupColumn("Material", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Amount", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(80.0f));
            ImGui::TableSetupColumn("Stacks", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(80.0f));
            ImGui::TableHeadersRow();

            const auto add_material_row = [](const char *name, int amount)
            {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(name);
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d", amount);
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%.2f", amount / 250.0f);
            };

            add_material_row("T5 Materials (any)", t5_mats);
            add_material_row("Mithril Ingots", mithril_ingots);
            add_material_row("Mithril Ore", mithril_ore);
            add_material_row("Elder Wood Planks", elder_wood_planks);
            add_material_row("Elder Wood Logs", elder_wood_logs);
            add_material_row("Dowels", dowels);
            add_material_row("Inscriptions", inscriptions);

            ImGui::EndTable();
        }

        ImGui::Spacing();
        const auto cost = find_price(data, price_request_id, "crafting_cost");
        const auto profit = find_price(data, price_request_id, "profit");
        ImGui::TextUnformatted("Total Cost");
        ImGui::SameLine(Theme::Scaled(CARD_LABEL_WIDTH_PX));
        if (cost.has_value())
            Theme::CoinText(*cost * count);
        else
            ImGui::TextDisabled("No price data yet");
        ImGui::TextUnformatted("Total Profit");
        ImGui::SameLine(Theme::Scaled(CARD_LABEL_WIDTH_PX));
        if (profit.has_value())
            render_profit(*profit * count);
        else
            ImGui::TextDisabled("No price data yet");
        Theme::EndCard();
    };

    static int num_shields = 1;
    static int num_tridents = 1;

    render_item("Krait Shield Materials", "krait-shield", "krait_shield_craft", &num_shields, 10, 4);
    if (side_by_side)
        ImGui::SameLine();
    render_item("Krait Trident Materials", "krait-trident", "krait_trident_craft", &num_tridents, 8, 6);
}

void RenderUI::render_gem_gold_calculator(const float width)
{
    using json = nlohmann::json;

    static char gold_input[12] = "100";
    static char gems_input[12] = "400";
    static std::optional<std::future<std::string>> coins_future; // gold -> gems
    static std::optional<std::future<std::string>> gems_future;  // gems -> gold
    static std::string gold_to_gems_result;
    static std::string gems_to_gold_result;
    static auto gold_for_gems = 0LL; // in copper

    const auto poll = [](std::optional<std::future<std::string>> &future, std::string &result, bool gems_out)
    {
        if (!future.has_value() || future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        try
        {
            const auto j = json::parse(future->get());
            if (j.contains("quantity"))
            {
                const long long quantity = j.value("quantity", 0LL);
                const long long per_gem = j.value("coins_per_gem", 0LL);
                char gold_per_gem[32];
                snprintf(gold_per_gem, sizeof(gold_per_gem), "%.4f", per_gem / 10000.0);
                if (gems_out)
                    result = std::to_string(quantity) + " gems  (" + gold_per_gem + " gold/gem)";
                else
                {
                    gold_for_gems = quantity;
                    result = std::string("(") + gold_per_gem + " gold/gem)";
                }
            }
            else
                result = j.contains("text") ? j["text"].get<std::string>() : "Unexpected response from GW2 API.";
        }
        catch (const std::exception &e)
        {
            result = std::string("Failed to parse response: ") + e.what();
        }
        future.reset();
    };

    const auto render_amount_input = [](const char *label, const char *id, char *text, const size_t size)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(Theme::Scaled(CARD_LABEL_WIDTH_PX));
        ImGui::SetNextItemWidth(Theme::Scaled(90.0f));
        ImGui::InputText(id, text, size, ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
    };

    Theme::BeginCard("Gem <-> Gold Exchange", ImVec2(width, Theme::CardHeight(2, 2)));

    render_amount_input("Gold", "##exchange-gold", gold_input, sizeof(gold_input));
    if (ImGui::Button("Convert to Gems"))
    {
        const long long copper = (std::max)(0LL, atoll(gold_input) * 10000LL);
        const auto url = L"https://api.guildwars2.com/v2/commerce/exchange/coins?quantity=" + std::to_wstring(copper);
        coins_future = HTTPClient::GetRequestAsync(url);
        gold_to_gems_result.clear();
    }
    if (!gold_to_gems_result.empty())
        ImGui::TextColored(Theme::GOLD_COLOR, "%s", gold_to_gems_result.c_str());

    render_amount_input("Gems", "##exchange-gems", gems_input, sizeof(gems_input));
    if (ImGui::Button("Convert to Gold"))
    {
        const long long gems = (std::max)(0LL, atoll(gems_input));
        const auto url = L"https://api.guildwars2.com/v2/commerce/exchange/gems?quantity=" + std::to_wstring(gems);
        gems_future = HTTPClient::GetRequestAsync(url);
        gems_to_gold_result.clear();
        gold_for_gems = 0;
    }
    if (gold_for_gems > 0)
    {
        Theme::CoinText(gold_for_gems);
        ImGui::SameLine();
    }
    if (!gems_to_gold_result.empty())
        ImGui::TextColored(Theme::GOLD_COLOR, "%s", gems_to_gold_result.c_str());

    Theme::EndCard();

    poll(coins_future, gold_to_gems_result, true);
    poll(gems_future, gems_to_gold_result, false);
}

void RenderUI::render_top_controls(Data &data, std::chrono::steady_clock::time_point &last_refresh_time)
{
    static auto started_gw2hb_download = false;
    static auto started_forge_download = false;
    static auto started_clicker_download = false;

    bool has_gw2hb_files = false;
    bool has_forge_files = false;
    bool has_clicker_files = false;

    bool is_outdated_gw2hb = false;
    bool is_outdated_forge = false;
    bool is_outdated_clicker = false;

    auto backend_exe = Globals::AddonPath / "GW2TP_Python.exe";
    has_gw2hb_files = std::filesystem::exists(backend_exe);
    auto forge_code_dir = Globals::AddonPath / "GW2_Forge.exe";
    has_forge_files = std::filesystem::exists(forge_code_dir);
    auto clicker_exe = Globals::AddonPath / "GW2_AutoClicker.exe";
    has_clicker_files = std::filesystem::exists(clicker_exe);

    if (has_gw2hb_files && !started_gw2hb_download && VersionIsLower(Settings::BackendVersion, latest_backend_version))
    {
        is_outdated_gw2hb = true;
        (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Outdated backend files detected.");
    }

    if (has_forge_files && !started_forge_download && VersionIsLower(Settings::ForgeVersion, latest_forge_version))
    {
        is_outdated_forge = true;
        (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Outdated forge files detected.");
    }

    if (has_clicker_files && !started_clicker_download && VersionIsLower(Settings::ClickerVersion, latest_clicker_version))
    {
        is_outdated_clicker = true;
        (void)Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Outdated clicker files detected.");
    }

    if ((!has_gw2hb_files || is_outdated_gw2hb) && !started_gw2hb_download)
    {
        started_gw2hb_download = true;
        Settings::BackendVersion = latest_backend_version;
        DownloadAndExtractDataAsync(Globals::AddonPath, backend_url, "GW2TP_Python.exe");
    }

    if ((!has_forge_files || is_outdated_forge) && !started_forge_download)
    {
        started_forge_download = true;
        Settings::ForgeVersion = latest_forge_version;
        DownloadAndExtractDataAsync(Globals::AddonPath, forge_url, "GW2_Forge.exe");
    }

    if ((!has_clicker_files || is_outdated_clicker) && !started_clicker_download)
    {
        started_clicker_download = true;
        Settings::ClickerVersion = latest_clicker_version;
        DownloadAndExtractDataAsync(Globals::AddonPath, clicker_url, "GW2_AutoClicker.exe");
    }

    static int num_forges = 0;
    static int num_clicks = 1;

    const auto *forge_button_label = "Start Forge Script";
    const auto *refresh_button_label = "Refresh Data";
    const auto *loading_label = "Loading...";
    const auto *clicker_button_label = "Start Auto Clicker";
    char time_text[50];
    RenderUI::render_last_update(time_text, sizeof(time_text), last_refresh_time);

    const auto input_width = Theme::Scaled(100.0f) + ImGui::CalcTextSize("Num forges").x + ImGui::GetStyle().ItemInnerSpacing.x;
    const auto clicker_input_width = Theme::Scaled(60.0f) + ImGui::CalcTextSize("Clicks").x + ImGui::GetStyle().ItemInnerSpacing.x;
    const auto forge_btn_width = ImGui::CalcTextSize(forge_button_label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    const auto refresh_btn_width = ImGui::CalcTextSize(refresh_button_label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    const auto clicker_btn_width = ImGui::CalcTextSize(clicker_button_label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    const auto loading_width = ImGui::CalcTextSize(loading_label).x;
    const auto spacing = ImGui::GetStyle().ItemSpacing.x;
    const auto update_text_width = ImGui::CalcTextSize(time_text).x + ImGui::GetStyle().FramePadding.x * 2.0f;

    const auto first_row_width = refresh_btn_width + spacing + update_text_width;
    const auto second_row_width = input_width + spacing + forge_btn_width + spacing + clicker_input_width + spacing + clicker_btn_width;

    center_group_with_width(first_row_width);

    if (data.loaded)
    {
        if (ImGui::Button(refresh_button_label))
        {
            data.loaded = false;
            data.requested = false;
            data.api_data.clear();
            data.futures.clear();
            data.requesting();
            last_refresh_time = std::chrono::steady_clock::now();
        }
    }
    else
    {
        ImGui::TextUnformatted(loading_label);
    }

    ImGui::SameLine();
    ImGui::TextUnformatted(time_text);

    ImGui::Spacing();

    center_group_with_width(second_row_width);

    ImGui::TextUnformatted("Num forges");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(100.0f));
    ImGui::InputInt("##NumForges", &num_forges, 1, 250);

    ImGui::SameLine();
    if (ImGui::Button(forge_button_label))
    {
        const auto forge_exe_path = (Globals::AddonPath / "GW2_Forge.exe").string();
        const auto forge_args = "-n " + std::to_string(num_forges);

        RenderUI::start_executable(forge_exe_path, forge_args, !Settings::ScriptsInBackground);
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    ImGui::TextUnformatted("Clicks");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(Theme::Scaled(100.0f));
    ImGui::InputInt("##Clicks", &num_clicks, 1, 1000);

    ImGui::SameLine();
    if (ImGui::Button(clicker_button_label))
    {
        const auto clicker_exe_path = (Globals::AddonPath / "GW2_AutoClicker.exe").string();
        const auto clicker_args = std::to_string(num_clicks);
        RenderUI::start_executable(clicker_exe_path, clicker_args, !Settings::ScriptsInBackground);
    }
}
