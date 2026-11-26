#include "translation_table.hpp"

#include <istream>
#include <ostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace zh {
namespace {

std::string translation_key(const std::string& line) {
    const auto separator = line.find('\t');
    return separator == std::string::npos ? std::string{} : line.substr(0, separator);
}

void append_lines(std::istream& input, std::vector<std::string>& lines,
                  std::unordered_map<std::string, std::size_t>& positions, bool replace) {
    std::string line;
    bool first_line = true;
    while (std::getline(input, line)) {
        if (first_line && line.starts_with("\xEF\xBB\xBF")) {
            line.erase(0, 3);
        }
        first_line = false;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto key = translation_key(line);
        if (key.empty()) {
            if (!line.empty()) {
                lines.push_back(line);
            }
            continue;
        }
        const auto found = positions.find(key);
        if (found != positions.end()) {
            if (replace) {
                const auto& original = lines[found->second];
                const auto original_first_tab = original.find('\t');
                const auto original_extra_tab = original_first_tab == std::string::npos
                    ? std::string::npos : original.find('\t', original_first_tab + 1);
                const auto localized_first_tab = line.find('\t');
                const auto localized_extra_tab = localized_first_tab == std::string::npos
                    ? std::string::npos : line.find('\t', localized_first_tab + 1);
                if (original_extra_tab != std::string::npos &&
                    localized_extra_tab == std::string::npos) {
                    line += original.substr(original_extra_tab);
                }
                lines[found->second] = std::move(line);
            }
            continue;
        }
        positions.emplace(key, lines.size());
        lines.push_back(std::move(line));
    }
}

}

void merge_translation_tables(std::istream& english,
                              const std::vector<std::istream*>& overlays,
                              std::ostream& merged) {
    std::vector<std::string> lines;
    std::unordered_map<std::string, std::size_t> positions;
    append_lines(english, lines, positions, false);
    for (std::istream* overlay : overlays) {
        if (overlay != nullptr) {
            append_lines(*overlay, lines, positions, true);
        }
    }
    for (const auto& line : lines) {
        merged << line << '\n';
    }
}

void merge_translation_tables(std::istream& english, std::istream& localized, std::ostream& merged) {
    merge_translation_tables(english, std::vector<std::istream*>{&localized}, merged);
}

}
