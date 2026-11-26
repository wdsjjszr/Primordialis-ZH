#include "runtime_helpers.hpp"

#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

}

int main() {
    try {
        // Edition parsing: BOM, whitespace, case, unknown fallback.
        {
            const auto standard = zh::parse_edition("\xEF\xBB\xBF  StAnDaRd \r\nignored");
            expect(standard.recognized && standard.edition == zh::TranslationEdition::Standard,
                   "standard edition should parse with BOM and whitespace");
            const auto detailed = zh::parse_edition("  DETAILED\n");
            expect(detailed.recognized && detailed.edition == zh::TranslationEdition::Detailed,
                   "detailed edition should parse case-insensitively");
            const auto empty = zh::parse_edition("   \r\n");
            expect(!empty.recognized && empty.edition == zh::TranslationEdition::Standard,
                   "empty edition should fall back to standard as unrecognized");
            const auto bogus = zh::parse_edition("custom_mode");
            expect(!bogus.recognized && bogus.edition == zh::TranslationEdition::Standard,
                   "unknown edition should fall back to standard");
        }

        // Font scale parsing: comments, bounds, trailing garbage.
        {
            const auto valid = zh::parse_font_scale("\xEF\xBB\xBF# comment\r\n  1.15  \r\n");
            expect(valid.valid && std::abs(valid.scale - 1.15f) < 1e-5f,
                   "valid font scale should parse");
            const auto low = zh::parse_font_scale("0.40");
            expect(!low.valid && low.scale == zh::default_font_scale,
                   "below-range font scale should fall back to default");
            const auto high = zh::parse_font_scale("2.50");
            expect(!high.valid && high.scale == zh::default_font_scale,
                   "above-range font scale should fall back to default");
            const auto garbage = zh::parse_font_scale("1.15px");
            expect(!garbage.valid && garbage.scale == zh::default_font_scale,
                   "font scale with trailing garbage should be rejected");
        }

        // Bool flag parsing.
        {
            expect(zh::parse_bool_flag("\xEF\xBB\xBF 1 \r\n"), "1 should parse as true");
            expect(zh::parse_bool_flag("TrUe"), "true should parse as true");
            expect(zh::parse_bool_flag("yes"), "yes should parse as true");
            expect(!zh::parse_bool_flag("0"), "0 should parse as false");
            expect(!zh::parse_bool_flag("false"), "false should parse as false");
            expect(!zh::parse_bool_flag(""), "empty should parse as false");
        }

        // ASCII fallback preserves ASCII and replaces non-ASCII and invalid bytes with '?'.
        {
            const std::string mixed = std::string("HP: 42 中文 ") + "\x80\xFF" + ".";
            expect(zh::make_ascii_fallback(mixed) == "HP: 42 ?? ??.",
                   "make_ascii_fallback should replace non-ASCII codepoints and invalid bytes with '?'");
        }

        // Optional extra_chars.txt loading with capacity cap and invalid UTF-8 guard.
        {
            std::set<char32_t> codepoints{U'A', U'中'};
            const auto added = zh::append_extra_codepoints("\xEF\xBB\xBF" "A中文测试", codepoints, 3);
            expect(added.valid_utf8 && added.added == 2 && added.skipped_capacity == 1,
                   "extra codepoints should respect non-ASCII capacity limit");
            expect(codepoints.contains(U'文') && codepoints.contains(U'测') && !codepoints.contains(U'试'),
                   "extra codepoints should insert in order until cap");

            std::string bad = "字";
            bad.push_back(static_cast<char>(0xFF));
            bad.append("体");
            const auto bad_result = zh::append_extra_codepoints(bad, codepoints, 10);
            expect(!bad_result.valid_utf8 && bad_result.added == 1 && codepoints.contains(U'字'),
                   "invalid UTF-8 in extra_chars should stop cleanly without corrupting existing codepoints");
        }

        // Production draw table builder.
        {
            const zh::GlyphMap glyph_map({U'0', U'A', U'\t', U'中', U'文'});
            std::vector<stbtt_packedchar> packed(glyph_map.size());
            std::vector<float> advances(glyph_map.size(), 10.0f);
            for (std::size_t slot = 0; slot < glyph_map.size(); ++slot) {
                const auto cp = *glyph_map.codepoint(static_cast<std::uint16_t>(slot));
                const unsigned short x0 = static_cast<unsigned short>(20 + slot * 20);
                const unsigned short y0 = static_cast<unsigned short>(40 + slot * 10);
                const float adv = cp < 0x80 ? 6.0f : 12.0f;
                packed[slot] = stbtt_packedchar{
                    x0, y0, static_cast<unsigned short>(x0 + 10), static_cast<unsigned short>(y0 + 12),
                    0.0f, -10.0f, adv, 5.0f, 2.0f};
                advances[slot] = adv;
            }
            const zh::LegacyGlyphTokens tokens(glyph_map, advances);
            const auto tables = zh::build_draw_tables(glyph_map, packed, tokens);

            const auto slot_zero = *glyph_map.slot(U'0');
            expect(tables.game_char_table['0'].x0 == packed[slot_zero].x0 / 2 &&
                       tables.draw_table[zh::draw_table_prefix + '0'].x0 == packed[slot_zero].x0 / 2,
                   "ASCII entries in both game_char_table and draw_table must use fresh halved UV coords");
            expect(tables.draw_table[zh::draw_table_prefix + '\t'].xadvance == 0.0f,
                   "tab soft-break advance must be zeroed in draw_table");
            for (std::uint8_t trail = 1; trail <= zh::LegacyGlyphTokens::max_glyphs_per_row; ++trail) {
                expect(tables.draw_table[zh::draw_table_prefix - 64 + trail].xadvance == 0.0f,
                       "trail byte scratch advances must be zeroed");
            }
            const auto tok = tokens.token(U'中').value();
            const auto slot_zhong = *glyph_map.slot(U'中');
            expect(tables.draw_table[tok.lead_row].xadvance == 12.0f,
                   "lead row advance must match group advance");
            expect(tables.draw_table[zh::draw_table_prefix + tok.token_slot].x0 ==
                       packed[slot_zhong].x0 / 2,
                   "token slot must store converted glyph UV coordinates");
        }

        // Keycode name localization and glyph collection.
        {
            expect(zh::localize_keycode_name("left mouse button") == "鼠标左键",
                   "left mouse button should localize to Chinese");
            expect(zh::localize_keycode_name("scroll wheel up") == "滚轮上",
                   "scroll wheel up should localize to Chinese");
            expect(zh::localize_keycode_name("spacebar") == "空格",
                   "spacebar should localize to Chinese");
            expect(zh::localize_keycode_name("w").empty(),
                   "single letter keys should stay unchanged");
            expect(!zh::localize_keycode_name("<missing text>", true).empty(),
                   "negative keycode rebind prompt should fall back to Chinese prompt");
            expect(zh::localize_keycode_name("<missing text>", false).empty(),
                   "non-rebind missing text must not be overwritten");
            std::set<char32_t> kc_codepoints;
            zh::append_keycode_name_codepoints(kc_codepoints);
            expect(kc_codepoints.contains(U'鼠') && kc_codepoints.contains(U'滚') &&
                       kc_codepoints.contains(U'空'),
                   "keycode localization codepoints must be collected into the atlas set");
        }

        std::cout << "Runtime helper checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
