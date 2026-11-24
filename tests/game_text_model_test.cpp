#include "legacy_glyph_tokens.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace {
void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        const zh::GlyphMap glyphs({U'A', U'中', U'文'});
        std::vector<float> advances(glyphs.size(), 5.0f);
        advances[*glyphs.slot(U'中')] = 10.0f;
        advances[*glyphs.slot(U'文')] = 10.0f;
        const zh::LegacyGlyphTokens tokens(glyphs, advances);
        std::string encoded;
        expect(zh::encode_legacy_text("A中文", tokens, encoded, true), "UTF-8 encode failed");

        std::array<float, 128 + 2048> char_data{};
        char_data[128 + 'A'] = 5.0f;
        std::map<std::uint16_t, char32_t> token_codepoints;
        for (const auto cp : {U'中', U'文'}) {
            const auto token = tokens.token(cp).value();
            char_data[token.lead_row] = 10.0f;
            token_codepoints.emplace(token.token_slot, cp);
        }
        char_data[128 + '\t'] = 0.0f;
        for (std::uint16_t trail = 1; trail <= 63; ++trail) {
            char_data[128 - 64 + trail] = 0.0f;
        }

        float measured_width = 0.0f;
        for (const unsigned char byte : encoded) {
            const auto signed_byte = static_cast<std::int8_t>(byte);
            measured_width += char_data[128 + signed_byte];
        }
        expect(measured_width == 25.0f, "legacy byte-wise width does not match glyph advances");

        std::u32string drawn;
        for (std::size_t i = 0; i < encoded.size();) {
            const auto byte = static_cast<unsigned char>(encoded[i++]);
            if (byte == '\t') continue;
            if ((byte & 0x80) == 0) {
                drawn.push_back(byte);
                continue;
            }
            expect(i < encoded.size(), "dangling lead byte");
            const auto trail = static_cast<unsigned char>(encoded[i++]);
            const auto slot = static_cast<std::uint16_t>(((byte & 0x1f) << 6) | (trail & 0x3f));
            const auto found = token_codepoints.find(slot);
            expect(found != token_codepoints.end(), "game-style two-byte decode missed a token");
            drawn.push_back(found->second);
        }
        expect(drawn == U"A中文", "game-style draw decode changed the glyph sequence");
        std::cout << "Game text model checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
