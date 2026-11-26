#include "runtime_helpers.hpp"

#include "charset.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace zh {
namespace {

std::string_view strip_bom(std::string_view text) noexcept {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }
    return text;
}

std::string_view trim_ascii(std::string_view text) noexcept {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
    }
    return text;
}

std::string_view first_line(std::string_view text) noexcept {
    const auto newline = text.find_first_of("\r\n");
    return newline == std::string_view::npos ? text : text.substr(0, newline);
}

std::string to_lower_ascii(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char value) {
        return static_cast<char>(std::tolower(value));
    });
    return out;
}

bool is_visible_non_ascii(char32_t cp) noexcept {
    if (cp < 0x80 || cp > 0x10FFFF) {
        return false;
    }
    if (cp <= 0x9F) {
        return false;
    }
    if (cp >= 0xD800 && cp <= 0xDFFF) {
        return false;
    }
    return true;
}

}

EditionParseResult parse_edition(std::string_view raw) noexcept {
    const auto cleaned = trim_ascii(first_line(strip_bom(raw)));
    if (cleaned.empty()) {
        return {TranslationEdition::Standard, false};
    }
    try {
        const auto lowered = to_lower_ascii(cleaned);
        if (lowered == "standard") {
            return {TranslationEdition::Standard, true};
        }
        if (lowered == "detailed") {
            return {TranslationEdition::Detailed, true};
        }
    } catch (...) {
    }
    return {TranslationEdition::Standard, false};
}

FontScaleParseResult parse_font_scale(std::string_view raw) noexcept {
    auto text = strip_bom(raw);
    std::string_view candidate;
    while (!text.empty()) {
        const auto newline = text.find_first_of("\r\n");
        const auto line = trim_ascii(newline == std::string_view::npos ? text : text.substr(0, newline));
        if (!line.empty() && line.front() != '#') {
            candidate = line;
            break;
        }
        if (newline == std::string_view::npos) {
            break;
        }
        text.remove_prefix(newline + 1);
    }
    if (candidate.empty()) {
        return {default_font_scale, false};
    }

    try {
        const std::string copy(candidate);
        char* end = nullptr;
        const float value = std::strtof(copy.c_str(), &end);
        if (end == copy.c_str() || *end != '\0' || !std::isfinite(value) ||
            value < min_font_scale || value > max_font_scale) {
            return {default_font_scale, false};
        }
        return {value, true};
    } catch (...) {
        return {default_font_scale, false};
    }
}

bool parse_bool_flag(std::string_view raw) noexcept {
    const auto cleaned = trim_ascii(first_line(strip_bom(raw)));
    if (cleaned.empty()) {
        return false;
    }
    try {
        const auto lowered = to_lower_ascii(cleaned);
        return lowered == "1" || lowered == "true" || lowered == "yes" || lowered == "on";
    } catch (...) {
        return false;
    }
}

std::string make_ascii_fallback(std::string_view input) {
    std::string result;
    result.reserve(input.size());
    std::size_t offset = 0;
    while (offset < input.size()) {
        char32_t codepoint = 0;
        if (try_decode_next(input, offset, codepoint)) {
            result.push_back(codepoint < 0x80 ? static_cast<char>(codepoint) : '?');
        } else {
            result.push_back('?');
            ++offset;
        }
    }
    return result;
}

namespace {

constexpr std::string_view rebind_prompt_zh = "按下按键进行绑定（按 Esc 取消）";

constexpr std::array<std::pair<std::string_view, std::string_view>, 54> keycode_name_table{{
    {"left mouse button", "鼠标左键"},
    {"right mouse button", "鼠标右键"},
    {"middle mouse button", "鼠标中键"},
    {"mouse button 4", "鼠标侧键 4"},
    {"mouse button 5", "鼠标侧键 5"},
    {"scroll wheel up", "滚轮上"},
    {"scroll wheel down", "滚轮下"},
    {"scroll wheel left", "滚轮左"},
    {"scroll wheel right", "滚轮右"},
    {"spacebar", "空格"},
    {"enter", "回车"},
    {"backspace", "退格"},
    {"tab", "Tab"},
    {"esc", "Esc"},
    {"ctrl", "Ctrl"},
    {"shift", "Shift"},
    {"alt", "Alt"},
    {"left shift", "左 Shift"},
    {"right shift", "右 Shift"},
    {"left control", "左 Ctrl"},
    {"right control", "右 Ctrl"},
    {"left alt", "左 Alt"},
    {"right alt", "右 Alt"},
    {"up arrow", "方向键上"},
    {"down arrow", "方向键下"},
    {"left arrow", "方向键左"},
    {"right arrow", "方向键右"},
    {"caps lock", "大写锁定"},
    {"num lock", "数字锁定"},
    {"scroll lock", "滚动锁定"},
    {"page up", "向上翻页"},
    {"page down", "向下翻页"},
    {"home", "Home"},
    {"end", "End"},
    {"ins", "Insert"},
    {"del", "Delete"},
    {"print screen", "截屏键"},
    {"pause", "暂停键"},
    {"numeric keypad 0", "小键盘 0"},
    {"numeric keypad 1", "小键盘 1"},
    {"numeric keypad 2", "小键盘 2"},
    {"numeric keypad 3", "小键盘 3"},
    {"numeric keypad 4", "小键盘 4"},
    {"numeric keypad 5", "小键盘 5"},
    {"numeric keypad 6", "小键盘 6"},
    {"numeric keypad 7", "小键盘 7"},
    {"numeric keypad 8", "小键盘 8"},
    {"numeric keypad 9", "小键盘 9"},
    {"volume up", "音量+"},
    {"volume down", "音量-"},
    {"volume mute", "静音"},
    {"left windows key (natural keyboard)", "左 Win 键"},
    {"right windows key (natural keyboard)", "右 Win 键"},
    {"applications key (natural keyboard)", "菜单键"},
}};

}

std::string_view localize_keycode_name(std::string_view english_name, bool is_rebind_prompt) noexcept {
    if (is_rebind_prompt && english_name == "<missing text>") {
        return rebind_prompt_zh;
    }
    for (const auto& [english, localized] : keycode_name_table) {
        if (english_name == english) {
            return localized;
        }
    }
    return {};
}

void append_keycode_name_codepoints(std::set<char32_t>& codepoints) {
    const auto collect = [&](std::string_view utf8) {
        std::size_t offset = 0;
        char32_t cp = 0;
        while (try_decode_next(utf8, offset, cp)) {
            codepoints.insert(cp);
        }
    };
    collect(rebind_prompt_zh);
    for (const auto& [english, localized] : keycode_name_table) {
        static_cast<void>(english);
        collect(localized);
    }
}

ExtraCharsResult append_extra_codepoints(std::string_view utf8,
                                         std::set<char32_t>& codepoints,
                                         std::size_t max_non_ascii) {
    ExtraCharsResult result{};
    std::size_t current_non_ascii = 0;
    for (const auto cp : codepoints) {
        if (is_visible_non_ascii(cp)) {
            ++current_non_ascii;
        }
    }

    const auto text = strip_bom(utf8);
    std::size_t offset = 0;
    char32_t codepoint = 0;
    while (offset < text.size()) {
        if (!try_decode_next(text, offset, codepoint)) {
            result.valid_utf8 = false;
            break;
        }
        if (!is_visible_non_ascii(codepoint)) {
            continue;
        }
        if (codepoints.contains(codepoint)) {
            continue;
        }
        if (current_non_ascii >= max_non_ascii) {
            ++result.skipped_capacity;
            continue;
        }
        codepoints.insert(codepoint);
        ++current_non_ascii;
        ++result.added;
    }
    return result;
}

RuntimeDrawTables build_draw_tables(const GlyphMap& glyph_map,
                                    const std::vector<stbtt_packedchar>& packed_glyphs,
                                    const LegacyGlyphTokens& tokens) {
    if (packed_glyphs.size() != glyph_map.size()) {
        throw std::invalid_argument("packed glyph count does not match the glyph map");
    }

    RuntimeDrawTables tables{};
    std::vector<stbtt_packedchar> converted(glyph_map.size());
    for (std::size_t slot = 0; slot < glyph_map.size(); ++slot) {
        const auto& packed = packed_glyphs[slot];
        converted[slot] = stbtt_packedchar{
            static_cast<unsigned short>(packed.x0 / 2),
            static_cast<unsigned short>(packed.y0 / 2),
            static_cast<unsigned short>(packed.x1 / 2),
            static_cast<unsigned short>(packed.y1 / 2),
            packed.xoff,
            packed.yoff,
            packed.xadvance,
            packed.xoff2,
            packed.yoff2,
        };
        const auto codepoint = *glyph_map.codepoint(static_cast<std::uint16_t>(slot));
        if (codepoint < 0x80) {
            tables.game_char_table[static_cast<std::size_t>(codepoint)] = converted[slot];
        }
    }

    // call_font.char_data points to draw_table[128].
    // Signed byte indexing maps:
    //   [  2..  31] <- lead bytes 0x82..0x9F (shared advance per lead row)
    //   [ 65.. 127] <- trail bytes 0xC1..0xFF (zero advance)
    //   [128.. 255] <- ASCII bytes 0x00..0x7F ('\t' zeroed as soft break)
    //   [257..2175] <- two-byte decoded token slots (row * 64 + trail)
    std::copy_n(tables.game_char_table.data(), draw_table_prefix,
                tables.draw_table.begin() + draw_table_prefix);

    for (std::size_t slot = 0; slot < glyph_map.size(); ++slot) {
        const auto codepoint = *glyph_map.codepoint(static_cast<std::uint16_t>(slot));
        if (codepoint < 0x80) {
            continue;
        }
        const auto token = tokens.token(codepoint);
        if (token) {
            tables.draw_table[draw_table_prefix + token->token_slot] = converted[slot];
        }
    }

    for (std::uint8_t trail = 1; trail <= LegacyGlyphTokens::max_glyphs_per_row; ++trail) {
        tables.draw_table[draw_table_prefix - 64 + trail].xadvance = 0.0f;
    }
    tables.draw_table[draw_table_prefix + '\t'].xadvance = 0.0f;

    const auto& lead_advances = tokens.lead_advances();
    for (std::size_t row = 0; row < lead_advances.size(); ++row) {
        tables.draw_table[LegacyGlyphTokens::first_lead_row + row].xadvance = lead_advances[row];
    }

    return tables;
}

}
