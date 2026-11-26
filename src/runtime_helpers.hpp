#pragma once

#include "glyph_map.hpp"
#include "imstb_truetype.h"
#include "legacy_glyph_tokens.hpp"

#include <array>
#include <cstddef>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace zh {

constexpr std::size_t draw_table_prefix = 128;
constexpr std::size_t draw_table_slots = 2048;
constexpr std::size_t game_char_table_slots = 1024;
constexpr float default_font_scale = 1.10f;
constexpr float min_font_scale = 0.50f;
constexpr float max_font_scale = 2.00f;

enum class TranslationEdition {
    Standard,
    Detailed,
};

struct EditionParseResult {
    TranslationEdition edition = TranslationEdition::Standard;
    bool recognized = true;
};

struct FontScaleParseResult {
    float scale = default_font_scale;
    bool valid = false;
};

struct ExtraCharsResult {
    std::size_t added = 0;
    std::size_t skipped_capacity = 0;
    bool valid_utf8 = true;
};

struct RuntimeDrawTables {
    std::array<stbtt_packedchar, game_char_table_slots> game_char_table{};
    std::array<stbtt_packedchar, draw_table_prefix + draw_table_slots> draw_table{};
};

EditionParseResult parse_edition(std::string_view raw) noexcept;
FontScaleParseResult parse_font_scale(std::string_view raw) noexcept;
bool parse_bool_flag(std::string_view raw) noexcept;
std::string make_ascii_fallback(std::string_view input);

std::string_view localize_keycode_name(std::string_view english_name, bool is_rebind_prompt = false) noexcept;
void append_keycode_name_codepoints(std::set<char32_t>& codepoints);

ExtraCharsResult append_extra_codepoints(
    std::string_view utf8,
    std::set<char32_t>& codepoints,
    std::size_t max_non_ascii = static_cast<std::size_t>(LegacyGlyphTokens::max_lead_rows) *
                                LegacyGlyphTokens::max_glyphs_per_row);

RuntimeDrawTables build_draw_tables(const GlyphMap& glyph_map,
                                    const std::vector<stbtt_packedchar>& packed_glyphs,
                                    const LegacyGlyphTokens& tokens);

}
