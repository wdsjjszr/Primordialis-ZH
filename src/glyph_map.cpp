#include "glyph_map.hpp"

#include <algorithm>
#include <stdexcept>

namespace zh {

GlyphMap::GlyphMap(const std::set<char32_t>& codepoints) {
    const auto is_glyph = [](char32_t codepoint) {
        return codepoint >= 0x20 && !(codepoint >= 0x7F && codepoint <= 0x9F);
    };
    for (const auto codepoint : codepoints) {
        if (codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
            throw std::invalid_argument("glyph map contains an invalid Unicode scalar");
        }
    }
    const auto glyph_count = static_cast<std::size_t>(
        std::count_if(codepoints.begin(), codepoints.end(), is_glyph));
    if (glyph_count > capacity) {
        throw std::length_error("glyph map exceeds the 2048-slot draw table");
    }

    codepoints_.reserve(glyph_count);
    std::uint16_t next_slot = 0;
    for (const auto codepoint : codepoints) {
        if (!is_glyph(codepoint)) {
            continue;
        }
        slots_.emplace(codepoint, next_slot++);
        codepoints_.push_back(codepoint);
    }
}

std::optional<std::uint16_t> GlyphMap::slot(char32_t codepoint) const noexcept {
    const auto found = slots_.find(codepoint);
    if (found == slots_.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::optional<char32_t> GlyphMap::codepoint(std::uint16_t slot) const noexcept {
    if (slot >= codepoints_.size()) {
        return std::nullopt;
    }
    return codepoints_[slot];
}

std::size_t GlyphMap::size() const noexcept {
    return codepoints_.size();
}

}
