#include "charset.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void expect_invalid(std::string_view text) {
    std::size_t offset = 0;
    char32_t codepoint = 0;
    try {
        zh::decode_next(text, offset, codepoint);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("invalid UTF-8 was accepted");
}

}

int main() {
    try {
        std::size_t offset = 0;
        char32_t codepoint = 0;
        constexpr std::string_view sample = "A\xE4\xB8\xAD\xF0\x9F\x8C\x8F";
        expect(zh::decode_next(sample, offset, codepoint) && codepoint == U'A', "ASCII decode failed");
        expect(zh::decode_next(sample, offset, codepoint) && codepoint == U'中', "BMP decode failed");
        expect(zh::decode_next(sample, offset, codepoint) && codepoint == U'🌏', "supplementary decode failed");
        expect(!zh::decode_next(sample, offset, codepoint), "decoder did not stop at end");
        expect_invalid("\xC0\x80");
        expect_invalid("\xE4\xB8");
        expect_invalid("\xED\xA0\x80");
        expect_invalid("\xF4\x90\x80\x80");

        const auto fixture = std::filesystem::temp_directory_path() /
            ("PrimordialisZH-charset-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()) + ".tsv");
        {
            std::ofstream output(fixture, std::ios::binary);
            output << "\xEF\xBB\xBF" "A\xE4\xB8\xAD\xF0\x9F\x8C\x8F\tA";
            expect(static_cast<bool>(output), "could not write TSV fixture");
        }
        const auto codepoints = zh::collect_codepoints({fixture});
        std::filesystem::remove(fixture);
        expect(codepoints.size() == 4, "TSV scan did not deduplicate or skip the BOM");
        expect(codepoints.contains(U'A') && codepoints.contains(U'中') && codepoints.contains(U'🌏') &&
                   codepoints.contains(U'\t'), "TSV scan lost a codepoint");
        std::cout << "UTF-8 decoder checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
