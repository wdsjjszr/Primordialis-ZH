#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace zh {

class GlyphMap {
public:
    static constexpr std::size_t capacity = 2048;

    explicit GlyphMap(const std::set<char32_t>& codepoints);

    std::optional<std::uint16_t> slot(char32_t codepoint) const noexcept;
    std::optional<char32_t> codepoint(std::uint16_t slot) const noexcept;
    std::size_t size() const noexcept;

private:
    std::map<char32_t, std::uint16_t> slots_;
    std::vector<char32_t> codepoints_;
};

}
