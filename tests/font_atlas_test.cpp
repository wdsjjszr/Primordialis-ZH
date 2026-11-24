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
        std::cout << "Font atlas UV alignment checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
