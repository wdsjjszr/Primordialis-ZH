#pragma once

#include <filesystem>
#include <set>
#include <string_view>
#include <vector>

namespace zh {

bool decode_next(std::string_view text, std::size_t& offset, char32_t& codepoint);
bool try_decode_next(std::string_view text, std::size_t& offset, char32_t& codepoint) noexcept;
std::set<char32_t> collect_codepoints(const std::vector<std::filesystem::path>& files);

}
