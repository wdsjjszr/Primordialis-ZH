#include "legacy_glyph_tokens.hpp"

#include <iostream>
#include <set>
#include <stdexcept>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

}

int main() {
    try {
        const zh::GlyphMap glyphs({U'A', U'中', U'文', U'🌏', U'，', U'（', U'【', U'】', U'字'});
        std::vector<float> advances(glyphs.size(), 1.0f);
        advances[*glyphs.slot(U'文')] = 2.0f;
        const zh::LegacyGlyphTokens tokens(glyphs, advances);

        const auto chinese = tokens.token(U'中');
        const auto earth = tokens.token(U'🌏');
        const auto writing = tokens.token(U'文');
        expect(chinese && earth && writing, "non-ASCII glyph token is missing");
        expect(chinese->lead_row == earth->lead_row && writing->lead_row != chinese->lead_row,
               "equal advances should share a lead row");
        expect(chinese->trail != earth->trail, "glyphs in one advance row need unique trails");

        std::string encoded;
        expect(zh::encode_legacy_text("A中文🌏", tokens, encoded),
               "valid UTF-8 text failed to encode");
        expect(encoded.size() == 7 && encoded[0] == 'A',
               "legacy text encoding produced the wrong bytes");
        expect(static_cast<unsigned char>(encoded[1]) == 0x80 + chinese->lead_row &&
                   static_cast<unsigned char>(encoded[2]) == 0xC0 + chinese->trail,
               "encoded lead/trail bytes do not match the token");
        const auto encoded_trail = static_cast<unsigned char>(encoded[2]);
        const auto signed_trail = static_cast<int>(encoded_trail) - 0x100;
        expect(encoded_trail >= 0xC1 && signed_trail >= -63 && signed_trail <= -1 &&
                   128 + signed_trail >= 65 && 128 + signed_trail <= 127,
               "encoded trails must use negative scratch records outside printable ASCII advances");
        expect(zh::encode_legacy_text("中缺文", tokens, encoded) && encoded.size() == 5 &&
                   encoded[2] == '?',
               "an unmapped codepoint should fall back without losing mapped neighbors");
        std::string byte_truncated = "A中";
        byte_truncated.append("\xE4\xB8", 2);
        expect(zh::encode_legacy_text(byte_truncated, tokens, encoded) &&
                   encoded.size() == 3 && encoded[0] == 'A',
               "byte-truncated CJK codepoint should leave a complete prefix");
        byte_truncated = "A中";
        byte_truncated.append("\xF0\x9F\x8C", 3);
        expect(zh::encode_legacy_text(byte_truncated, tokens, encoded) &&
                   encoded.size() == 3 && encoded[0] == 'A',
               "byte-truncated supplementary codepoint should leave a complete prefix");
        expect(!zh::encode_legacy_text("A\xE4 ", tokens, encoded) && encoded.empty(),
               "invalid UTF-8 inside text should still be rejected");
        expect(zh::encode_legacy_text("中文A", tokens, encoded, true) &&
                   encoded.size() == 7 && encoded[2] == '\t' && encoded[5] == '\t' &&
                   encoded[6] == 'A',
               "CJK soft-break delimiters should stay between complete glyph tokens");
        expect(zh::encode_legacy_text("中，文（字", tokens, encoded, true),
               "punctuation text should encode");
        const auto comma = tokens.token(U'，');
        const auto opening = tokens.token(U'（');
        const std::string comma_bytes{static_cast<char>(0x80 + comma->lead_row),
                                      static_cast<char>(0xC0 + comma->trail)};
        const std::string opening_bytes{static_cast<char>(0x80 + opening->lead_row),
                                        static_cast<char>(0xC0 + opening->trail)};
        const auto comma_position = encoded.find(comma_bytes);
        const auto opening_position = encoded.find(opening_bytes);
        expect(comma_position == 2 && encoded[comma_position - 1] != '\t' &&
                   opening_position != std::string::npos && encoded[opening_position + 2] != '\t',
               "soft-break points must not precede closing punctuation or follow opening punctuation");
        expect(zh::encode_legacy_text("按【A】中", tokens, encoded, true),
               "lenticular bracket text should encode");
        const auto lbr = tokens.token(U'【');
        const auto rbr = tokens.token(U'】');
        const std::string lbr_bytes{static_cast<char>(0x80 + lbr->lead_row),
                                    static_cast<char>(0xC0 + lbr->trail)};
        const std::string rbr_bytes{static_cast<char>(0x80 + rbr->lead_row),
                                    static_cast<char>(0xC0 + rbr->trail)};
        const auto lbr_pos = encoded.find(lbr_bytes);
        const auto rbr_pos = encoded.find(rbr_bytes);
        expect(lbr_pos != std::string::npos && encoded[lbr_pos + 2] == 'A' &&
                   rbr_pos != std::string::npos && encoded[rbr_pos - 1] != '\t',
               "soft-break points must treat lenticular brackets as opening/closing punctuation");
        expect(zh::encode_legacy_text("Café", tokens, encoded) && encoded == "Cafe",
               "unmapped Latin accents should fall back to their ASCII base letters");

        std::set<char32_t> too_many;
        std::vector<float> many_advances;
        for (std::uint32_t cp = 0x1000; cp < 0x1000 + 32; ++cp) {
            too_many.insert(static_cast<char32_t>(cp));
            many_advances.push_back(static_cast<float>(cp));
        }
        try {
            const zh::GlyphMap too_many_glyphs(too_many);
            static_cast<void>(zh::LegacyGlyphTokens(too_many_glyphs, many_advances));
        } catch (const std::length_error&) {
            const zh::GlyphMap expanded_glyphs([] {
                std::set<char32_t> codepoints;
                for (std::uint32_t cp = 0x4E00; cp < 0x4E00 + 1890; ++cp) {
                    codepoints.insert(static_cast<char32_t>(cp));
                }
                return codepoints;
            }());
            std::vector<float> expanded_advances(expanded_glyphs.size(), 1.0f);
            const zh::LegacyGlyphTokens expanded_tokens(expanded_glyphs, expanded_advances);
            const auto last_token = expanded_tokens.token(static_cast<char32_t>(0x4E00 + 1889));
            expect(expanded_tokens.size() == 1890 && last_token && last_token->token_slot == 2047 &&
                       last_token->glyph_slot == expanded_glyphs.slot(
                           static_cast<char32_t>(0x4E00 + 1889)).value(),
                   "1890 two-byte glyph tokens should reach parser index 2047");
            std::cout << "Legacy glyph token checks passed\n";
            return 0;
        }
        throw std::runtime_error("more than 30 advance rows should be rejected");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
