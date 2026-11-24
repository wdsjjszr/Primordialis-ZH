#pragma once

#include <iosfwd>

namespace zh {

void merge_translation_tables(std::istream& english, std::istream& localized, std::ostream& merged);

}
