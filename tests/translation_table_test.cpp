#include "translation_table.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {

void expect(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

}

int main() {
    try {
        // Basic merge with BOM, CRLF on both sides, and extra-column preservation.
        {
            std::istringstream english("\xEF\xBB\xBFlanguage\tEnglish\r\nname\tEnglish\r\n"
                                       "known\tOriginal text\r\nmissing\tEnglish fallback\r\n"
                                       "metadata\tSource label\tstable-id\r\n");
            std::istringstream localized("\xEF\xBB\xBFlanguage\tzh_CN\r\nname\t简体中文\r\n"
                                         "known\t已翻译\r\nmetadata\t中文标签\r\nnew_key\t新增项目\r\n");
            std::ostringstream merged;
            zh::merge_translation_tables(english, localized, merged);
            expect(merged.str() == "language\tzh_CN\nname\t简体中文\nknown\t已翻译\n"
                                   "missing\tEnglish fallback\nmetadata\t中文标签\tstable-id\n"
                                   "new_key\t新增项目\n",
                   "localized entries should strip BOM/CRLF, override English, and preserve extra columns");
        }

        // Layered merge: English <- Standard <- Detailed overlay.
        {
            std::istringstream english("k_only_en\tEN only\n"
                                       "k_std\tEN std\tcol3\n"
                                       "k_det\tEN det\tcol3\n");
            std::istringstream standard("k_std\t标准中文\n"
                                        "k_det\t标准说明\n");
            std::istringstream detailed("\xEF\xBB\xBFk_det\t详细说明\r\n");
            std::ostringstream merged;
            zh::merge_translation_tables(english, std::vector<std::istream*>{&standard, &detailed},
                                         merged);
            expect(merged.str() == "k_only_en\tEN only\n"
                                   "k_std\t标准中文\tcol3\n"
                                   "k_det\t详细说明\tcol3\n",
                   "layered merge should apply standard then detailed overlay while keeping English fallback");
        }

        std::cout << "Translation fallback checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
