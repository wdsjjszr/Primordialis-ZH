#include "charset.hpp"
#include "glyph_map.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: charset_scan <translation.tsv> [translation.tsv ...]\n";
        return 2;
    }

    try {
        std::vector<std::filesystem::path> files;
        for (int i = 1; i < argc; ++i) {
            files.emplace_back(argv[i]);
        }
        const auto codepoints = zh::collect_codepoints(files);
        const zh::GlyphMap glyph_map(codepoints);
        const auto non_ascii = std::count_if(codepoints.begin(), codepoints.end(), [](char32_t cp) {
            return cp > 0x7F;
        });
        std::cout << "unique_codepoints=" << codepoints.size() << " unique_non_ascii=" << non_ascii
                  << " glyph_slots=" << glyph_map.size() << '/' << zh::GlyphMap::capacity << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
