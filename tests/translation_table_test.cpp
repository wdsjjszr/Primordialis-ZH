#include "translation_table.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

}

int main() {
    try {
        std::istringstream english("\xEF\xBB\xBFlanguage\tEnglish\r\nname\tEnglish\r\n"
                                   "known\tOriginal text\r\nmissing\tEnglish fallback\r\n"
                                   "metadata\tSource label\tstable-id\r\n");
        std::istringstream localized("language\tzh_CN\nname\t简体中文\nknown\t已翻译\nnew_key\t新增项目\n");
        std::ostringstream merged;
        zh::merge_translation_tables(english, localized, merged);
        expect(merged.str() == "language\tzh_CN\nname\t简体中文\nknown\t已翻译\n"
                               "missing\tEnglish fallback\nmetadata\tSource label\tstable-id\n"
                               "new_key\t新增项目\n",
               "localized entries should override English while untranslated keys fall back");
        std::cout << "Translation fallback checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
