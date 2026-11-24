#pragma once

#include "glyph_map.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zh {

struct LegacyGlyphToken {
    std::uint16_t glyph_slot;
    std::uint16_t token_slot;
    std::uint8_t lead_row;
    std::uint8_t trail;
};

class LegacyGlyphTokens {
public:
    static constexpr std::uint8_t first_lead_row = 2;
    static constexpr std::uint8_t max_lead_rows = 30;
    static constexpr std::uint8_t max_glyphs_per_row = 63;

    LegacyGlyphTokens(const GlyphMap& glyphs, const std::vector<float>& advances);

    std::optional<LegacyGlyphToken> token(char32_t codepoint) const noexcept;
    const std::vector<float>& lead_advances() const noexcept;
    std::size_t size() const noexcept;

private:
    std::map<char32_t, LegacyGlyphToken> tokens_;
    std::vector<float> lead_advances_;
};

bool encode_legacy_text(std::string_view utf8, const LegacyGlyphTokens& tokens,
                        std::string& encoded, bool break_after_non_ascii = false);

}
