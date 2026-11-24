#pragma once

#include "imstb_truetype.h"

#include <vector>

namespace zh {

bool repack_atlas_for_fixed_game_uv(int width, int height,
                                    std::vector<unsigned char>& bitmap,
                                    std::vector<std::vector<stbtt_packedchar>>& glyph_rows,
                                    const std::vector<unsigned int>& oversampling);

}
