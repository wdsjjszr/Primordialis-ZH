#include "font_atlas.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

}

int main() {
    try {
        constexpr int width = 32;
        constexpr int height = 24;
        std::vector<unsigned char> bitmap(width * height);
        std::vector<std::vector<stbtt_packedchar>> rows(1, std::vector<stbtt_packedchar>(2));
        rows[0][0] = stbtt_packedchar{1, 1, 4, 6, 1.0f, 2.0f, 7.0f, 4.0f, 7.0f};
        rows[0][1] = stbtt_packedchar{8, 2, 13, 5, 3.0f, 4.0f, 9.0f, 8.0f, 7.0f};
        for (unsigned int y = 1; y < 6; ++y) {
            for (unsigned int x = 1; x < 4; ++x) {
                bitmap[y * width + x] = static_cast<unsigned char>(y * 10 + x);
            }
        }
        for (unsigned int y = 2; y < 5; ++y) {
            for (unsigned int x = 8; x < 13; ++x) {
                bitmap[y * width + x] = static_cast<unsigned char>(100 + y * 10 + x);
            }
        }

        expect(zh::repack_atlas_for_fixed_game_uv(width, height, bitmap, rows, {1}),
               "small glyph atlas should repack");
        for (const auto& glyph : rows[0]) {
            expect((glyph.x0 | glyph.y0 | glyph.x1 | glyph.y1) % 2 == 0,
                   "UV corners must align to two pixels");
            expect(glyph.xadvance > 0.0f, "repacking must preserve font metrics");
        }
        expect(rows[0][0].x1 - rows[0][0].x0 == 4 && rows[0][0].y1 - rows[0][0].y0 == 6,
               "odd glyph extents must gain transparent padding to preserve UV precision");
        expect(rows[0][1].x1 - rows[0][1].x0 == 6 && rows[0][1].y1 - rows[0][1].y0 == 4,
               "even-aligned extents must retain their source pixels");
        expect(rows[0][0].x1 - rows[0][0].x0 == rows[0][0].xoff2 - rows[0][0].xoff &&
                   rows[0][0].y1 - rows[0][0].y0 == rows[0][0].yoff2 - rows[0][0].yoff,
               "quad size must match UV size after padding");
        expect(bitmap[rows[0][0].y0 * width + rows[0][0].x0] == 11 &&
                   bitmap[rows[0][0].y0 * width + rows[0][0].x0 + 2] == 13,
               "repacking must preserve glyph bitmap pixels");
        expect(bitmap[rows[0][1].y0 * width + rows[0][1].x0] == 128,
               "second glyph bitmap pixels were not copied");

        std::vector<unsigned char> oversampled_bitmap(width * height);
        std::vector<std::vector<stbtt_packedchar>> oversampled_rows(
            1, std::vector<stbtt_packedchar>(1));
        oversampled_rows[0][0] = stbtt_packedchar{1, 1, 4, 6, 1.0f, 2.0f,
                                                  7.0f, 2.5f, 4.5f};
        expect(zh::repack_atlas_for_fixed_game_uv(width, height, oversampled_bitmap,
                                                   oversampled_rows, {2}),
               "oversampled glyph atlas should repack");
        const auto& oversampled_glyph = oversampled_rows[0][0];
        expect(oversampled_glyph.x1 - oversampled_glyph.x0 ==
                   (oversampled_glyph.xoff2 - oversampled_glyph.xoff) * 2.0f &&
                   oversampled_glyph.y1 - oversampled_glyph.y0 ==
                   (oversampled_glyph.yoff2 - oversampled_glyph.yoff) * 2.0f,
               "UV size must match the quad at the oversampling scale");

        // Property checks across multiple shelves and mixed 2x/1x oversampling.
        constexpr int prop_width = 128;
        constexpr int prop_height = 128;
        std::vector<unsigned char> prop_bitmap(prop_width * prop_height, 0);
        std::vector<std::vector<stbtt_packedchar>> prop_rows(2);
        const std::vector<unsigned int> prop_oversampling{2, 1};
        for (int i = 0; i < 12; ++i) {
            const unsigned short w = static_cast<unsigned short>(5 + (i % 5));
            const unsigned short h = static_cast<unsigned short>(7 + (i % 4));
            const unsigned short src_x = static_cast<unsigned short>((i % 6) * 16 + 1);
            const unsigned short src_y = static_cast<unsigned short>((i / 6) * 16 + 1);
            prop_bitmap[src_y * prop_width + src_x] = static_cast<unsigned char>(20 + i);
            prop_rows[0].push_back(stbtt_packedchar{
                src_x, src_y, static_cast<unsigned short>(src_x + w), static_cast<unsigned short>(src_y + h),
                0.0f, 0.0f, 10.0f, static_cast<float>(w) / 2.0f, static_cast<float>(h) / 2.0f});
        }
        for (int i = 0; i < 8; ++i) {
            const unsigned short w = static_cast<unsigned short>(9 + (i % 4));
            const unsigned short h = static_cast<unsigned short>(11 + (i % 3));
            const unsigned short src_x = static_cast<unsigned short>((i % 4) * 24 + 2);
            const unsigned short src_y = static_cast<unsigned short>(64 + (i / 4) * 24 + 2);
            prop_bitmap[src_y * prop_width + src_x] = static_cast<unsigned char>(80 + i);
            prop_rows[1].push_back(stbtt_packedchar{
                src_x, src_y, static_cast<unsigned short>(src_x + w), static_cast<unsigned short>(src_y + h),
                1.0f, -2.0f, 14.0f, 1.0f + static_cast<float>(w), -2.0f + static_cast<float>(h)});
        }
        expect(zh::repack_atlas_for_fixed_game_uv(prop_width, prop_height, prop_bitmap,
                                                  prop_rows, prop_oversampling),
               "multi-row mixed oversampling atlas should repack");

        struct Box {
            int x0, y0, x1, y1;
        };
        std::vector<Box> placed;
        for (std::size_t row_idx = 0; row_idx < prop_rows.size(); ++row_idx) {
            const auto os = static_cast<float>(prop_oversampling[row_idx]);
            for (const auto& g : prop_rows[row_idx]) {
                expect(g.x0 < g.x1 && g.y0 < g.y1 && g.x1 <= prop_width && g.y1 <= prop_height,
                       "repacked glyph must lie strictly inside atlas bounds");
                expect(((g.x0 | g.y0 | g.x1 | g.y1) & 1U) == 0U,
                       "all repacked UV coordinates must be even");
                expect((g.x1 - g.x0) == (g.xoff2 - g.xoff) * os &&
                           (g.y1 - g.y0) == (g.yoff2 - g.yoff) * os,
                       "quad extents must match UV extents at each row's oversampling factor");
                placed.push_back({g.x0, g.y0, g.x1, g.y1});
            }
        }
        for (std::size_t i = 0; i < placed.size(); ++i) {
            for (std::size_t j = i + 1; j < placed.size(); ++j) {
                const bool separated_x = (placed[i].x1 + 4 <= placed[j].x0) ||
                                         (placed[j].x1 + 4 <= placed[i].x0);
                const bool separated_y = (placed[i].y1 + 4 <= placed[j].y0) ||
                                         (placed[j].y1 + 4 <= placed[i].y0);
                expect(separated_x || separated_y,
                       "repacked glyphs must not overlap and must keep at least 4 texels spacing");
            }
        }

        // Overflow must fail cleanly without mutating the source atlas.
        std::vector<unsigned char> tiny_bitmap(16 * 16, 42);
        std::vector<std::vector<stbtt_packedchar>> tiny_rows(
            1, std::vector<stbtt_packedchar>{stbtt_packedchar{0, 0, 14, 14, 0.0f, 0.0f, 14.0f, 14.0f, 14.0f}});
        const auto original_tiny_rows = tiny_rows;
        expect(!zh::repack_atlas_for_fixed_game_uv(16, 16, tiny_bitmap, tiny_rows, {1}),
               "oversized glyph should fail to repack cleanly");
        expect(tiny_bitmap[0] == 42 && tiny_rows[0][0].x1 == original_tiny_rows[0][0].x1,
               "failed repack must leave source bitmap and glyph rows unchanged");

        std::cout << "Font atlas UV alignment checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
