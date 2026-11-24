#include "glyph_map.hpp"

#include <iostream>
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
        const zh::GlyphMap map({U'A', U'中', U'🌏'});
        expect(map.size() == 3, "glyph map size is incorrect");
        expect(map.slot(U'A') == 0 && map.slot(U'中') == 1 && map.slot(U'🌏') == 2,
               "glyph slots are not deterministic");
        expect(map.codepoint(2) == U'🌏' && !map.codepoint(3), "reverse lookup is incorrect");
        expect(!map.slot(U'缺'), "missing codepoint unexpectedly has a slot");
        expect(!map.slot(U'\n') && !map.slot(U'\t'), "layout controls should not consume glyph slots");

        for (const auto invalid : {static_cast<char32_t>(0xD800), static_cast<char32_t>(0x110000)}) {
            try {
                static_cast<void>(zh::GlyphMap({invalid}));
            } catch (const std::invalid_argument&) {
                continue;
            }
            throw std::runtime_error("invalid Unicode scalar was accepted");
        }

        std::set<char32_t> full;
        for (std::uint32_t cp = 0x1000; cp < 0x1000 + zh::GlyphMap::capacity; ++cp) {
            full.insert(static_cast<char32_t>(cp));
        }
        expect(zh::GlyphMap(full).size() == zh::GlyphMap::capacity, "2048 slots should fit");
        full.insert(0x2000);
        try {
            static_cast<void>(zh::GlyphMap(full));
        } catch (const std::length_error&) {
            std::cout << "Glyph map checks passed\n";
            return 0;
        }
        throw std::runtime_error("more than 2048 codepoints were accepted");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
