#include "imstb_truetype.h"

#include "charset.hpp"
#include "font_atlas.hpp"
#include "glyph_map.hpp"
#include "legacy_glyph_tokens.hpp"
#include "runtime_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
    if (argc < 5) {
        std::cerr << "Usage: font_probe <font.ttf> [--scale <factor>] [--extra <chars.txt>] "
                     "<size_px> [more_sizes ...] -- <translation.tsv> [more.tsv ...]\n";
        return 2;
    }

    try {
        float font_scale = zh::default_font_scale;
        std::vector<std::filesystem::path> extra_files;
        std::vector<float> font_sizes;
        int separator = 2;
        while (separator < argc && std::string_view(argv[separator]) != "--") {
            const std::string_view arg(argv[separator]);
            if (arg == "--scale") {
                if (separator + 1 >= argc) {
                    throw std::invalid_argument("--scale requires a numeric factor");
                }
                const auto parsed = zh::parse_font_scale(argv[separator + 1]);
                if (!parsed.valid) {
                    throw std::invalid_argument("font scale must be between 0.50 and 2.00");
                }
                font_scale = parsed.scale;
                separator += 2;
                continue;
            }
            if (arg == "--extra") {
                if (separator + 1 >= argc) {
                    throw std::invalid_argument("--extra requires a file path");
                }
                extra_files.emplace_back(argv[separator + 1]);
                separator += 2;
                continue;
            }
            const float font_size = std::stof(argv[separator++]);
            if (font_size <= 0.0f) {
                throw std::invalid_argument("font sizes must be positive");
            }
            font_sizes.push_back(font_size);
        }
        if (font_sizes.empty() || separator + 1 >= argc) {
            throw std::invalid_argument("provide at least one font size and one translation TSV");
        }

        std::ifstream input(argv[1], std::ios::binary);
        if (!input) {
            throw std::runtime_error(std::string("cannot open font: ") + argv[1]);
        }
        const std::vector<unsigned char> font_data{
            std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};

        std::vector<std::filesystem::path> translation_files;
        for (int i = separator + 1; i < argc; ++i) {
            translation_files.emplace_back(argv[i]);
        }

        auto translation_codepoints = zh::collect_codepoints(translation_files);
        zh::append_keycode_name_codepoints(translation_codepoints);
        for (char32_t codepoint = 0x20; codepoint <= 0x7E; ++codepoint) {
            translation_codepoints.insert(codepoint);
        }
        for (const auto& extra_file : extra_files) {
            std::ifstream extra_stream(extra_file, std::ios::binary);
            if (!extra_stream) {
                throw std::runtime_error("cannot open extra chars file: " + extra_file.string());
            }
            const std::string extra_bytes{
                std::istreambuf_iterator<char>(extra_stream), std::istreambuf_iterator<char>()};
            const auto appended = zh::append_extra_codepoints(extra_bytes, translation_codepoints);
            if (!appended.valid_utf8) {
                throw std::runtime_error("invalid UTF-8 in extra chars file: " + extra_file.string());
            }
        }
        const zh::GlyphMap glyph_map(translation_codepoints);
        std::vector<char32_t> codepoints;
        codepoints.reserve(glyph_map.size());
        for (std::size_t slot = 0; slot < glyph_map.size(); ++slot) {
            codepoints.push_back(*glyph_map.codepoint(static_cast<std::uint16_t>(slot)));
        }

        static_assert(sizeof(int) == sizeof(char32_t));
        stbtt_fontinfo font{};
        if (stbtt_InitFont(&font, font_data.data(), stbtt_GetFontOffsetForIndex(font_data.data(), 0)) == 0) {
            throw std::runtime_error("stb_truetype could not initialize this font");
        }

        std::vector<char32_t> missing;
        std::map<int, std::size_t> non_ascii_advances;
        for (const auto codepoint : codepoints) {
            const int glyph = stbtt_FindGlyphIndex(&font, static_cast<int>(codepoint));
            if (glyph == 0) {
                missing.push_back(codepoint);
            } else if (codepoint >= 0x80) {
                int advance = 0;
                int left_bearing = 0;
                stbtt_GetGlyphHMetrics(&font, glyph, &advance, &left_bearing);
                ++non_ascii_advances[advance];
            }
        }

        std::size_t token_rows_required = 0;
        for (const auto& [advance, count] : non_ascii_advances) {
            static_cast<void>(advance);
            token_rows_required +=
                (count + zh::LegacyGlyphTokens::max_glyphs_per_row - 1) /
                zh::LegacyGlyphTokens::max_glyphs_per_row;
        }

        constexpr int atlas_width = 8192;
        constexpr int atlas_height = 4096;
        std::vector<unsigned char> bitmap(static_cast<std::size_t>(atlas_width) * atlas_height);
        std::vector<std::vector<stbtt_packedchar>> packed(
            font_sizes.size(), std::vector<stbtt_packedchar>(codepoints.size()));
        std::vector<stbtt_pack_range> ranges(font_sizes.size());
        std::vector<unsigned int> oversampling(font_sizes.size());
        for (std::size_t i = 0; i < font_sizes.size(); ++i) {
            ranges[i].font_size = font_sizes[i] * font_scale;
            ranges[i].array_of_unicode_codepoints = reinterpret_cast<int*>(codepoints.data());
            ranges[i].num_chars = static_cast<int>(codepoints.size());
            ranges[i].chardata_for_range = packed[i].data();
            oversampling[i] = i < 2 ? 2U : 1U;
        }

        stbtt_pack_context context{};
        if (stbtt_PackBegin(&context, bitmap.data(), atlas_width, atlas_height, 0, 1, nullptr) == 0) {
            throw std::runtime_error("stb_truetype could not initialize the atlas packer");
        }
        int pack_ok = 1;
        for (std::size_t i = 0; i < ranges.size(); ++i) {
            stbtt_PackSetOversampling(&context, oversampling[i], oversampling[i]);
            pack_ok &= stbtt_PackFontRanges(&context, font_data.data(), 0, &ranges[i], 1);
        }
        stbtt_PackEnd(&context);
        const bool repack_ok = pack_ok != 0 &&
            zh::repack_atlas_for_fixed_game_uv(atlas_width, atlas_height, bitmap, packed, oversampling);
        bool quad_uv_match = repack_ok;
        for (std::size_t row = 0; row < packed.size(); ++row) {
            for (const auto& glyph : packed[row]) {
                if (glyph.x1 == glyph.x0 || glyph.y1 == glyph.y0) {
                    continue;
                }
                const auto width = static_cast<float>(glyph.x1 - glyph.x0);
                const auto height = static_cast<float>(glyph.y1 - glyph.y0);
                if (std::abs(width - (glyph.xoff2 - glyph.xoff) * oversampling[row]) > 0.01f ||
                    std::abs(height - (glyph.yoff2 - glyph.yoff) * oversampling[row]) > 0.01f) {
                    quad_uv_match = false;
                }
            }
        }

        std::cout << "glyph_slots=" << codepoints.size() << '/' << zh::GlyphMap::capacity
                  << " missing_glyphs=" << missing.size() << " shared_atlas=" << atlas_width << 'x'
                  << atlas_height << " sizes_px=";
        for (std::size_t i = 0; i < font_sizes.size(); ++i) {
            const auto visible_count = static_cast<std::size_t>(std::count_if(
                packed[i].begin(), packed[i].end(), [](const stbtt_packedchar& glyph) {
                    return glyph.x1 > glyph.x0 && glyph.y1 > glyph.y0;
                }));
            if (i != 0) {
                std::cout << ',';
            }
            std::cout << font_sizes[i] << ':' << visible_count;
        }
        std::cout << " pack=" << (repack_ok ? "ok, UV-aligned" : "failed")
                  << " quad_uv_match=" << (quad_uv_match ? "yes" : "no")
                  << " non_ascii_advance_classes=" << non_ascii_advances.size()
                  << " token_lead_rows=" << token_rows_required << "/"
                  << static_cast<unsigned int>(zh::LegacyGlyphTokens::max_lead_rows) << '\n';

        if (!missing.empty()) {
            std::cerr << "missing_codepoints=";
            for (const auto codepoint : missing) {
                std::cerr << " U+" << std::hex << static_cast<std::uint32_t>(codepoint);
            }
            std::cerr << std::dec << '\n';
        }
        return missing.empty() && repack_ok && quad_uv_match &&
                token_rows_required <= zh::LegacyGlyphTokens::max_lead_rows ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
