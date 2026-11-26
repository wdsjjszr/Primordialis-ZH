#pragma once

#include "imstb_truetype.h"

#include <cstdint>
#include <type_traits>

namespace zh::abi {

struct real_2 {
    float x;
    float y;
};
static_assert(sizeof(real_2) == 8);
static_assert(std::is_standard_layout_v<real_2> && std::is_trivially_copyable_v<real_2>);

struct real_4 {
    float x;
    float y;
    float z;
    float w;
};
static_assert(sizeof(real_4) == 16);
static_assert(std::is_standard_layout_v<real_4> && std::is_trivially_copyable_v<real_4>);

struct text_params {
    float scale;
    real_2 orientation;
    float shadow;
    float outline;
    real_4 shadow_color;
    real_4 outline_color;
    real_2 clip_size;
    float wrap_width;
    float wrap_indent;
    float fixed_width;
};
static_assert(sizeof(text_params) == 72);
static_assert(std::is_standard_layout_v<text_params> && std::is_trivially_copyable_v<text_params>);

struct font_info {
    std::uint32_t texture;
    stbtt_fontinfo info;
    float size;
    stbtt_packedchar* char_data;
};
static_assert(sizeof(font_info) == 184);
static_assert(std::is_standard_layout_v<font_info> && std::is_trivially_copyable_v<font_info>);

}
