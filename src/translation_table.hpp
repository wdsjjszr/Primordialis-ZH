#pragma once

#include <iosfwd>
#include <vector>

namespace zh {

void merge_translation_tables(std::istream& english, std::istream& localized, std::ostream& merged);
void merge_translation_tables(std::istream& english,
                              const std::vector<std::istream*>& overlays,
                              std::ostream& merged);

}
