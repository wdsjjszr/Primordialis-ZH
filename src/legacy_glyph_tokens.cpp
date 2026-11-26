#include "legacy_glyph_tokens.hpp"

#include "charset.hpp"

#include <cmath>
#include <cstdint>
#include <map>
#include <stdexcept>

namespace zh {

LegacyGlyphTokens::LegacyGlyphTokens(const GlyphMap& glyphs, const std::vector<float>& advances) {
    if (advances.size() != glyphs.size()) {
        throw std::invalid_argument("glyph advance count does not match the glyph map");
    }

    std::map<float, std::vector<std::pair<char32_t, std::uint16_t>>> groups;
    for (std::size_t slot = 0; slot < glyphs.size(); ++slot) {
        const auto codepoint = glyphs.codepoint(static_cast<std::uint16_t>(slot));
        if (!codepoint) {
            throw std::logic_error("glyph map has a missing slot");
        }
        if (*codepoint < 0x80) {
            continue;
        }
        const float advance = advances[slot];
        if (!std::isfinite(advance) || advance < 0.0f) {
            throw std::invalid_argument("glyph advance must be finite and nonnegative");
        }
        groups[advance].emplace_back(*codepoint, static_cast<std::uint16_t>(slot));
    }

    std::size_t rows_required = 0;
    for (const auto& [advance, members] : groups) {
        static_cast<void>(advance);
        rows_required += (members.size() + max_glyphs_per_row - 1) / max_glyphs_per_row;
    }
    if (rows_required > max_lead_rows) {
        throw std::length_error("font advances exceed the 1890-codepoint legacy token capacity");
    }

    lead_advances_.reserve(rows_required);
    std::uint8_t next_row = first_lead_row;
    for (const auto& [advance, members] : groups) {
        for (std::size_t offset = 0; offset < members.size(); ++offset) {
            if (offset % max_glyphs_per_row == 0) {
                lead_advances_.push_back(advance);
                ++next_row;
            }
            const auto row = static_cast<std::uint8_t>(next_row - 1);
            const auto trail = static_cast<std::uint8_t>(offset % max_glyphs_per_row + 1);
            const auto token_slot = static_cast<std::uint16_t>(row * 64 + trail);
            const auto [codepoint, glyph_slot] = members[offset];
            const LegacyGlyphToken token{glyph_slot, token_slot, row, trail};
            tokens_.emplace(codepoint, token);
        }
    }
}

std::optional<LegacyGlyphToken> LegacyGlyphTokens::token(char32_t codepoint) const noexcept {
    const auto found = tokens_.find(codepoint);
    if (found == tokens_.end()) {
        return std::nullopt;
    }
    return found->second;
}

const std::vector<float>& LegacyGlyphTokens::lead_advances() const noexcept {
    return lead_advances_;
}

std::size_t LegacyGlyphTokens::size() const noexcept {
    return tokens_.size();
}

namespace {

bool is_incomplete_utf8_suffix(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) {
        return false;
    }

    const auto lead = static_cast<unsigned char>(text[offset]);
    std::size_t length = 0;
    if (lead >= 0xC2 && lead <= 0xDF) {
        length = 2;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        length = 3;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        length = 4;
    } else {
        return false;
    }

    if (length <= text.size() - offset) {
        return false;
    }
    for (std::size_t i = offset + 1; i < text.size(); ++i) {
        const auto continuation = static_cast<unsigned char>(text[i]);
        if ((continuation & 0xC0) != 0x80) {
            return false;
        }
        if (i == offset + 1 &&
            ((lead == 0xE0 && continuation < 0xA0) || (lead == 0xED && continuation > 0x9F) ||
             (lead == 0xF0 && continuation < 0x90) || (lead == 0xF4 && continuation > 0x8F))) {
            return false;
        }
    }
    return true;
}

}

bool encode_legacy_text(std::string_view utf8, const LegacyGlyphTokens& tokens,
                        std::string& encoded, bool break_after_non_ascii) {
    encoded.clear();
    encoded.reserve(utf8.size());
    std::size_t offset = 0;
    char32_t codepoint = 0;
    while (offset < utf8.size()) {
        const auto codepoint_offset = offset;
        if (!try_decode_next(utf8, offset, codepoint)) {
            if (is_incomplete_utf8_suffix(utf8, codepoint_offset)) {
                break;
            }
            encoded.clear();
            return false;
        }

        if (codepoint < 0x80) {
            encoded.push_back(static_cast<char>(codepoint));
            continue;
        }
        const auto token = tokens.token(codepoint);
        if (!token) {
            switch (codepoint) {
            case U'À': case U'Á': case U'Â': case U'Ã': case U'Ä': case U'Å': encoded.push_back('A'); break;
            case U'Æ': encoded.append("AE"); break;
            case U'Ç': encoded.push_back('C'); break;
            case U'È': case U'É': case U'Ê': case U'Ë': encoded.push_back('E'); break;
            case U'Ì': case U'Í': case U'Î': case U'Ï': encoded.push_back('I'); break;
            case U'Ð': encoded.push_back('D'); break;
            case U'Ñ': encoded.push_back('N'); break;
            case U'Ò': case U'Ó': case U'Ô': case U'Õ': case U'Ö': case U'Ø': encoded.push_back('O'); break;
            case U'Ù': case U'Ú': case U'Û': case U'Ü': encoded.push_back('U'); break;
            case U'Ý': encoded.push_back('Y'); break;
            case U'Þ': encoded.push_back('P'); break;
            case U'à': case U'á': case U'â': case U'ã': case U'ä': case U'å': encoded.push_back('a'); break;
            case U'æ': encoded.append("ae"); break;
            case U'ç': encoded.push_back('c'); break;
            case U'è': case U'é': case U'ê': case U'ë': encoded.push_back('e'); break;
            case U'ì': case U'í': case U'î': case U'ï': encoded.push_back('i'); break;
            case U'ð': encoded.push_back('d'); break;
            case U'ñ': encoded.push_back('n'); break;
            case U'ò': case U'ó': case U'ô': case U'õ': case U'ö': case U'ø': encoded.push_back('o'); break;
            case U'ù': case U'ú': case U'û': case U'ü': encoded.push_back('u'); break;
            case U'ý': case U'ÿ': encoded.push_back('y'); break;
            case U'þ': encoded.push_back('p'); break;
            case U'ß': encoded.append("ss"); break;
            default: encoded.push_back('?'); break;
            }
            continue;
        }
        encoded.push_back(static_cast<char>(0x80 + token->lead_row));
        encoded.push_back(static_cast<char>(0xC0 + token->trail));
        const auto current_is_opening = [](char32_t value) {
            constexpr std::u32string_view opening = U"（《「『“‘【";
            return opening.find(value) != std::u32string_view::npos;
        };
        const auto next_is_closing = [](char32_t value) {
            constexpr std::u32string_view closing = U"，。、；：！？）》」』”’…—】";
            return closing.find(value) != std::u32string_view::npos;
        };
        char32_t next_codepoint = 0;
        std::size_t next_offset = offset;
        const bool has_next = offset < utf8.size() &&
            try_decode_next(utf8, next_offset, next_codepoint);
        if (break_after_non_ascii && has_next && utf8[offset] != '\n' &&
            !next_is_closing(next_codepoint) && !current_is_opening(codepoint)) {
            encoded.push_back('\t');
        }
    }
    return true;
}

}
