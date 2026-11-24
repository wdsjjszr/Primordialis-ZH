#include "font_atlas.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>

namespace zh {
namespace {

struct GlyphRect {
    std::size_t row;
    std::size_t glyph;
    unsigned int width;
    unsigned int height;
};

unsigned int even(unsigned int value) {
    return (value + 1U) & ~1U;
}

}

bool repack_atlas_for_fixed_game_uv(int width, int height,
                                    std::vector<unsigned char>& bitmap,
                                    std::vector<std::vector<stbtt_packedchar>>& glyph_rows,
                                    const std::vector<unsigned int>& oversampling) {
    if (width <= 0 || height <= 0 ||
        bitmap.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        throw std::invalid_argument("font atlas dimensions do not match its bitmap");
    }
    if (oversampling.size() != glyph_rows.size() ||
        std::any_of(oversampling.begin(), oversampling.end(), [](unsigned int value) {
            return value == 0;
        })) {
        throw std::invalid_argument("font oversampling must provide a nonzero factor per row");
    }

    std::vector<GlyphRect> rectangles;
    for (std::size_t row = 0; row < glyph_rows.size(); ++row) {
        for (std::size_t glyph = 0; glyph < glyph_rows[row].size(); ++glyph) {
            const auto& packed = glyph_rows[row][glyph];
            if (packed.x1 == packed.x0 || packed.y1 == packed.y0) {
                continue;
            }
            if (packed.x1 > width || packed.y1 > height || packed.x1 < packed.x0 ||
                packed.y1 < packed.y0) {
                throw std::invalid_argument("packed glyph lies outside the source atlas");
            }
            rectangles.push_back({row, glyph,
                                  static_cast<unsigned int>(packed.x1 - packed.x0),
                                  static_cast<unsigned int>(packed.y1 - packed.y0)});
        }
    }

    std::sort(rectangles.begin(), rectangles.end(), [](const GlyphRect& a, const GlyphRect& b) {
        const auto a_height = even(a.height) + 4U;
        const auto b_height = even(b.height) + 4U;
        return a_height != b_height ? a_height > b_height : even(a.width) > even(b.width);
    });

    std::vector<unsigned char> repacked(bitmap.size());
    auto updated_rows = glyph_rows;
    unsigned int x = 0;
    unsigned int y = 0;
    unsigned int shelf_height = 0;
    for (const auto& rect : rectangles) {
        const auto packed_width = even(rect.width) + 4U;
        const auto packed_height = even(rect.height) + 4U;
        if (packed_width > static_cast<unsigned int>(width) ||
            packed_height > static_cast<unsigned int>(height)) {
            return false;
        }
        if (x + packed_width > static_cast<unsigned int>(width)) {
            y += shelf_height;
            x = 0;
            shelf_height = 0;
        }
        if (y + packed_height > static_cast<unsigned int>(height)) {
            return false;
        }

        const auto dst_x = x + 2U;
        const auto dst_y = y + 2U;
        const auto& src = glyph_rows[rect.row][rect.glyph];
        for (unsigned int row = 0; row < rect.height; ++row) {
            const auto src_offset = static_cast<std::size_t>(src.y0 + row) * width + src.x0;
            const auto dst_offset = static_cast<std::size_t>(dst_y + row) * width + dst_x;
            std::memcpy(repacked.data() + dst_offset, bitmap.data() + src_offset, rect.width);
        }

        auto& dst = updated_rows[rect.row][rect.glyph];
        dst.x0 = static_cast<unsigned short>(dst_x);
        dst.y0 = static_cast<unsigned short>(dst_y);
        dst.x1 = static_cast<unsigned short>(dst_x + even(rect.width));
        dst.y1 = static_cast<unsigned short>(dst_y + even(rect.height));
        const auto scale = static_cast<float>(oversampling[rect.row]);
        dst.xoff2 += static_cast<float>(even(rect.width) - rect.width) / scale;
        dst.yoff2 += static_cast<float>(even(rect.height) - rect.height) / scale;
        x += packed_width;
        shelf_height = std::max(shelf_height, packed_height);
    }

    bitmap.swap(repacked);
    glyph_rows.swap(updated_rows);
    return true;
}

}
