#include "charset.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace zh {

bool decode_next(std::string_view text, std::size_t& offset, char32_t& codepoint) {
    if (try_decode_next(text, offset, codepoint)) {
        return true;
    }
    if (offset == text.size()) {
        return false;
    }
    throw std::invalid_argument("invalid UTF-8 sequence at offset " + std::to_string(offset));
}

bool try_decode_next(std::string_view text, std::size_t& offset, char32_t& codepoint) noexcept {
    if (offset == text.size()) {
        return false;
    }

    const auto first = static_cast<unsigned char>(text[offset]);
    std::size_t length = 0;
    char32_t value = 0;
    if (first <= 0x7F) {
        length = 1;
        value = first;
    } else if (first >= 0xC2 && first <= 0xDF) {
        length = 2;
        value = first & 0x1F;
    } else if (first >= 0xE0 && first <= 0xEF) {
        length = 3;
        value = first & 0x0F;
    } else if (first >= 0xF0 && first <= 0xF4) {
        length = 4;
        value = first & 0x07;
    } else {
        return false;
    }

    if (offset + length > text.size()) {
        return false;
    }

    for (std::size_t i = 1; i < length; ++i) {
        const auto next = static_cast<unsigned char>(text[offset + i]);
        if ((next & 0xC0) != 0x80) {
            return false;
        }
        if (i == 1 && ((first == 0xE0 && next < 0xA0) || (first == 0xED && next > 0x9F) ||
                       (first == 0xF0 && next < 0x90) || (first == 0xF4 && next > 0x8F))) {
            return false;
        }
        value = (value << 6) | (next & 0x3F);
    }

    codepoint = value;
    offset += length;
    return true;
}

std::set<char32_t> collect_codepoints(const std::vector<std::filesystem::path>& files) {
    std::set<char32_t> result;
    for (const auto& file : files) {
        std::ifstream input(file, std::ios::binary);
        if (!input) {
            throw std::runtime_error("cannot open translation file: " + file.string());
        }

        const std::string bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        std::size_t offset = bytes.starts_with("\xEF\xBB\xBF") ? 3 : 0;
        char32_t codepoint = 0;
        while (decode_next(bytes, offset, codepoint)) {
            result.insert(codepoint);
        }
    }
    return result;
}

}
