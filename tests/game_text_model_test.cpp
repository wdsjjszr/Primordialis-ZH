#include "legacy_glyph_tokens.hpp"
#include "runtime_helpers.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// Matches the game's wrap candidate dispatch table in get_text_size / draw_text.
bool is_game_break_candidate(unsigned char byte) {
    return byte == '\t' || byte == '\r' || byte == ' ' || byte == '(' || byte == ')' ||
           byte == '.' || byte == '[' || byte == ']' || byte == '{' || byte == '}';
}

// Reference model of the game's wrapped line-breaking pass (signed char index, rollback to candidate,
// dropping the candidate byte itself and resuming at candidate + 1).
std::vector<std::string> simulate_game_wrap(const std::string& encoded,
                                            const stbtt_packedchar* char_data,
                                            float wrap_width) {
    std::vector<std::string> lines;
    std::size_t line_start = 0;
    std::size_t i = 0;
    float line_width = 0.0f;
    bool has_candidate = false;
    std::size_t last_candidate = 0;

    while (i < encoded.size()) {
        const auto byte = static_cast<unsigned char>(encoded[i]);
        if (byte == '\n') {
            lines.push_back(encoded.substr(line_start, i - line_start));
            ++i;
            line_start = i;
            line_width = 0.0f;
            has_candidate = false;
            continue;
        }
        if (is_game_break_candidate(byte)) {
            has_candidate = true;
            last_candidate = i;
        }
        const auto signed_byte = static_cast<std::int8_t>(byte);
        line_width += char_data[signed_byte].xadvance;
        if (has_candidate && line_width > wrap_width) {
            lines.push_back(encoded.substr(line_start, last_candidate - line_start));
            i = last_candidate + 1;
            line_start = i;
            line_width = 0.0f;
            has_candidate = false;
            continue;
        }
        ++i;
    }
    lines.push_back(encoded.substr(line_start));
    return lines;
}

std::u32string simulate_game_draw(const std::string& encoded,
                                  const stbtt_packedchar* char_data,
                                  const std::map<std::uint16_t, char32_t>& token_codepoints,
                                  const std::map<char32_t, unsigned short>& expected_x0) {
    std::u32string drawn;
    for (std::size_t i = 0; i < encoded.size();) {
        const auto byte = static_cast<unsigned char>(encoded[i++]);
        if (byte == '\t') {
            continue;
        }
        if ((byte & 0x80) == 0) {
            const auto cp = static_cast<char32_t>(byte);
            const auto expected = expected_x0.find(cp);
            if (expected != expected_x0.end()) {
                expect(char_data[byte].x0 == expected->second,
                       "ASCII draw glyph used stale atlas coordinates");
            }
            drawn.push_back(cp);
            continue;
        }
        expect(i < encoded.size(), "dangling lead byte");
        const auto trail = static_cast<unsigned char>(encoded[i++]);
        const auto slot = static_cast<std::uint16_t>(((byte & 0x1f) << 6) | (trail & 0x3f));
        const auto found = token_codepoints.find(slot);
        expect(found != token_codepoints.end(), "game-style two-byte decode missed a token");
        expect(char_data[slot].x0 == expected_x0.at(found->second),
               "two-byte token draw glyph used mismatched atlas coordinates");
        drawn.push_back(found->second);
    }
    return drawn;
}

}

int main() {
    try {
        std::set<char32_t> codepoints{U' ', U':', U'0', U'1', U'2', U'A', U'F', U'P', U'S', U'\t',
                                      U'中', U'文', U'，', U'测', U'试', U'（', U'内', U'容', U'）'};
        const zh::GlyphMap glyphs(codepoints);
        std::vector<stbtt_packedchar> packed(glyphs.size());
        std::vector<float> advances(glyphs.size());
        std::map<char32_t, unsigned short> expected_x0;
        for (std::size_t slot = 0; slot < glyphs.size(); ++slot) {
            const auto cp = *glyphs.codepoint(static_cast<std::uint16_t>(slot));
            const float adv = cp < 0x80 ? 5.0f : 10.0f;
            const unsigned short x0 = static_cast<unsigned short>(100 + slot * 16);
            packed[slot] = stbtt_packedchar{
                x0, 20, static_cast<unsigned short>(x0 + 8), 32,
                0.0f, -10.0f, adv, 8.0f, 2.0f};
            advances[slot] = adv;
            expected_x0.emplace(cp, static_cast<unsigned short>(x0 / 2));
        }
        const zh::LegacyGlyphTokens tokens(glyphs, advances);
        const auto tables = zh::build_draw_tables(glyphs, packed, tokens);
        const stbtt_packedchar* char_data = tables.draw_table.data() + zh::draw_table_prefix;

        std::map<std::uint16_t, char32_t> token_codepoints;
        for (const auto cp : codepoints) {
            if (cp >= 0x80) {
                token_codepoints.emplace(tokens.token(cp).value().token_slot, cp);
            }
        }

        // 1. Mixed ASCII + digits + CJK width & UV verification.
        std::string encoded;
        expect(zh::encode_legacy_text("FPS: 120 中文", tokens, encoded, true),
               "UTF-8 encode failed");
        float measured_width = 0.0f;
        for (const unsigned char byte : encoded) {
            const auto signed_byte = static_cast<std::int8_t>(byte);
            measured_width += char_data[signed_byte].xadvance;
        }
        // 9 ASCII chars * 5.0f + 2 CJK chars * 10.0f = 65.0f.
        expect(std::abs(measured_width - 65.0f) < 1e-4f,
               "legacy byte-wise width does not match mixed ASCII/digit/CJK advances");
        expect(simulate_game_draw(encoded, char_data, token_codepoints, expected_x0) ==
                   U"FPS: 120 中文",
               "game-style draw decode changed the mixed glyph sequence");

        // 2. Wrapped line-breaking with CJK punctuation kinsoku rules.
        std::string wrapped_encoded;
        expect(zh::encode_legacy_text("中文，测试（内容）", tokens, wrapped_encoded, true),
               "CJK punctuation sentence failed to encode");
        const auto lines = simulate_game_wrap(wrapped_encoded, char_data, 25.0f);
        expect(lines.size() >= 3, "sentence should wrap into multiple lines");
        std::u32string rejoined;
        for (const auto& line : lines) {
            const auto decoded_line = simulate_game_draw(line, char_data, token_codepoints, expected_x0);
            expect(!decoded_line.empty(), "wrapped lines must not be empty");
            expect(decoded_line.front() != U'，' && decoded_line.front() != U'）',
                   "closing punctuation must not appear at the start of a wrapped line");
            expect(decoded_line.back() != U'（',
                   "opening punctuation must not remain orphaned at the end of a wrapped line");
            rejoined += decoded_line;
        }
        expect(rejoined == U"中文，测试（内容）",
               "wrapping across CJK soft breaks must not drop any characters");

        std::cout << "Game text model checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
