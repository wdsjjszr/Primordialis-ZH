#include <windows.h>
#include <GL/gl.h>
#include <string>

#include "generated/data_types.h"

#include "imstb_truetype.h"

#include "charset.hpp"
#include "font_atlas.hpp"
#include "glyph_map.hpp"
#include "legacy_glyph_tokens.hpp"
#include "translation_table.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

#ifndef PZH_VERSION
#define PZH_VERSION unknown
#endif
#define PZH_STRINGIFY_INNER(value) #value
#define PZH_STRINGIFY(value) PZH_STRINGIFY_INNER(value)

namespace {

// Nucleus is MSVC-built; only this pointer-only prefix has a stable MinGW ABI.
struct NucleusPrefix {
    void* (*ResolveSymbol)(const char*);
    void* (*CreateHook)(const char*, void*);
};
using InitFontsFn = void (*)(void*, char*, float*, int);
using LoadTranslationsFn = void (*)(char*);
using DrawTextFn = void (*)(char*, float, float, P::real_4*, P::real_2, P::font_info*, P::text_params*);
using GetTextSizeFn = P::real_2 (*)(char*, P::font_info*, P::text_params*);

constexpr int atlas_width = 8192;
constexpr int atlas_height = 4096;
constexpr GLint atlas_internal_format_r8 = 0x8229;
constexpr std::size_t draw_table_prefix = 128;
constexpr std::size_t draw_table_slots = 2048;

struct RuntimeFont {
    float size = 0.0f;
    P::stbtt_packedchar* game_char_data = nullptr;
    std::array<P::stbtt_packedchar, draw_table_prefix + draw_table_slots> draw_table{};
    std::unique_ptr<zh::LegacyGlyphTokens> tokens;
};

struct FontBridge {
    explicit FontBridge(const std::set<char32_t>& codepoints) : glyph_map(codepoints) {}

    zh::GlyphMap glyph_map;
    std::array<RuntimeFont, 4> fonts;
};

std::filesystem::path module_path;
std::unique_ptr<FontBridge> font_bridge;
InitFontsFn original_init_fonts = nullptr;
LoadTranslationsFn original_load_translations = nullptr;
DrawTextFn original_draw_text = nullptr;
GetTextSizeFn original_get_text_size = nullptr;
volatile LONG hooks_ready = 0;
volatile LONG fallback_logged = 0;
SRWLOCK font_bridge_lock = SRWLOCK_INIT;
SRWLOCK log_lock = SRWLOCK_INIT;

struct SharedBridgeLock {
    explicit SharedBridgeLock(SRWLOCK* lock) : lock(lock) { AcquireSRWLockShared(lock); }
    ~SharedBridgeLock() { ReleaseSRWLockShared(lock); }
    SRWLOCK* lock;
};

thread_local std::string encoded_text;

void WriteLog(const char* message) {
    if (module_path.empty()) {
        return;
    }
    const auto path = module_path / L"PrimordialisZH.log";
    AcquireSRWLockExclusive(&log_lock);
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE | FILE_READ_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        ReleaseSRWLockExclusive(&log_lock);
        return;
    }

    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 1024 * 1024) {
        SetFilePointer(file, 0, nullptr, FILE_BEGIN);
        SetEndOfFile(file);
    }
    SetFilePointer(file, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(file, message, static_cast<DWORD>(lstrlenA(message)), &written, nullptr);
    CloseHandle(file);
    ReleaseSRWLockExclusive(&log_lock);
}

void StartLogSession() {
    const auto path = module_path / L"PrimordialisZH.log";
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                    nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        reinterpret_cast<const unsigned char*>(dos) + dos->e_lfanew);
    char line[160]{};
    std::snprintf(line, sizeof(line), "[%04u-%02u-%02u %02u:%02u:%02u] PrimordialisZH %s; game_timestamp=%08lX; image_size=%08lX\r\n",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
                  PZH_STRINGIFY(PZH_VERSION),
                  static_cast<unsigned long>(nt->FileHeader.TimeDateStamp),
                  static_cast<unsigned long>(nt->OptionalHeader.SizeOfImage));
    DWORD written = 0;
    WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
    CloseHandle(file);
}

std::filesystem::path GetModuleDirectory() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&GetModuleDirectory), &self)) {
        throw std::runtime_error("cannot locate the mod DLL");
    }
    std::wstring buffer(32768, L'\0');
    const auto length = GetModuleFileNameW(self, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length == buffer.size()) {
        throw std::runtime_error("cannot read the mod DLL path");
    }
    buffer.resize(length);
    return std::filesystem::path(buffer).parent_path();
}

std::string GetGamePath(const std::filesystem::path& path) {
    const auto wide = path.wstring();
    BOOL used_default = FALSE;
    const int bytes = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide.c_str(), -1,
                                         nullptr, 0, nullptr, &used_default);
    if (bytes > 0 && !used_default) {
        std::string result(static_cast<std::size_t>(bytes), '\0');
        WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide.c_str(), -1, result.data(), bytes,
                            nullptr, &used_default);
        if (!used_default) {
            result.pop_back();
            return result;
        }
    }
    std::wstring short_path(32768, L'\0');
    const auto short_length = GetShortPathNameW(path.c_str(), short_path.data(),
                                                static_cast<DWORD>(short_path.size()));
    if (short_length == 0 || short_length >= short_path.size()) {
        throw std::runtime_error("game cannot represent the merged translation path");
    }
    short_path.resize(short_length);
    const int short_bytes = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, short_path.c_str(), -1,
                                                nullptr, 0, nullptr, &used_default);
    if (short_bytes <= 0 || used_default) {
        throw std::runtime_error("game cannot represent the merged translation path");
    }
    std::string result(static_cast<std::size_t>(short_bytes), '\0');
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, short_path.c_str(), -1, result.data(),
                        short_bytes, nullptr, &used_default);
    if (used_default) {
        throw std::runtime_error("game cannot represent the merged translation path");
    }
    result.pop_back();
    return result;
}

std::filesystem::path GetTranslationTablePath() {
    const auto edition_path = module_path / L"translations" / L"edition.txt";
    std::ifstream edition_file(edition_path, std::ios::binary);
    std::string edition = "standard";
    if (edition_file) {
        std::getline(edition_file, edition);
        if (edition.starts_with("\xEF\xBB\xBF")) {
            edition.erase(0, 3);
        }
        while (!edition.empty() && std::isspace(static_cast<unsigned char>(edition.back()))) {
            edition.pop_back();
        }
        const auto first = std::find_if_not(edition.begin(), edition.end(), [](unsigned char value) {
            return std::isspace(value) != 0;
        });
        edition.erase(edition.begin(), first);
        std::transform(edition.begin(), edition.end(), edition.begin(), [](unsigned char value) {
            return static_cast<char>(std::tolower(value));
        });
    }

    if (edition == "standard") {
        return module_path / L"translations" / L"translations_zh_CN.tsv";
    }
    if (edition == "detailed") {
        return module_path / L"translations" / L"translations_zh_CN_detailed.tsv";
    }
    WriteLog("unrecognized edition.txt value; using standard translations\r\n");
    return module_path / L"translations" / L"translations_zh_CN.tsv";
}

std::filesystem::path GamePathFromAnsi(const char* path) {
    const int length = MultiByteToWideChar(CP_ACP, 0, path, -1, nullptr, 0);
    if (length <= 0) {
        throw std::runtime_error("cannot decode the game's translation path");
    }
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(CP_ACP, 0, path, -1, wide.data(), length) <= 0) {
        throw std::runtime_error("cannot decode the game's translation path");
    }
    wide.pop_back();
    return std::filesystem::path(wide);
}

std::size_t FindFontIndex(const P::font_info* font) {
    if (font_bridge == nullptr || font == nullptr) {
        return 4;
    }
    for (std::size_t i = 0; i < font_bridge->fonts.size(); ++i) {
        if (font->char_data == font_bridge->fonts[i].game_char_data) {
            return i;
        }
    }
    return font_bridge->fonts.size();
}

bool HasHighBytes(const char* text) {
    if (text == nullptr) {
        return false;
    }
    for (auto* byte = reinterpret_cast<const unsigned char*>(text); *byte != 0; ++byte) {
        if (*byte >= 0x80) {
            return true;
        }
    }
    return false;
}

bool IsSupportedGameBuild() {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
    if (dos == nullptr || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        dos->e_lfanew > 0x100000) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        reinterpret_cast<const unsigned char*>(dos) + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) {
        return false;
    }
    const auto timestamp = nt->FileHeader.TimeDateStamp;
    const auto image_size = nt->OptionalHeader.SizeOfImage;
    return (timestamp == 0xFC279CAB && image_size == 0x00232000) ||
           (timestamp == 0x5B974F2B && image_size == 0x00234000);
}

std::string MakeAsciiFallback(std::string_view input) {
    std::string result;
    result.reserve(input.size());
    std::size_t offset = 0;
    while (offset < input.size()) {
        char32_t codepoint = 0;
        if (zh::try_decode_next(input, offset, codepoint)) {
            result.push_back(codepoint < 0x80 ? static_cast<char>(codepoint) : '?');
        } else {
            result.push_back('?');
            ++offset;
        }
    }
    return result;
}

bool PrepareLegacyCall(P::font_info* font, const char* text, P::font_info& call_font,
                       const char*& call_text) {
    if (text == nullptr || font == nullptr || font_bridge == nullptr) {
        return false;
    }
    const auto font_index = FindFontIndex(font);
    if (font_index >= font_bridge->fonts.size() || font->char_data == nullptr) {
        return false;
    }

    const std::string_view source(text);
    auto& runtime_font = font_bridge->fonts[font_index];
    if (!zh::encode_legacy_text(source, *runtime_font.tokens, encoded_text, true)) {
        return false;
    }

    call_font = *font;
    call_font.char_data = runtime_font.draw_table.data() + draw_table_prefix;
    call_text = encoded_text.c_str();
    return true;
}

void InitializeFontBridge(void* fonts, char* font_data, float* sizes, int count) {
    static_cast<void>(font_data);
    if (count != 4 || fonts == nullptr || sizes == nullptr) {
        throw std::runtime_error("expected four initialized game font records");
    }

    const auto font_path = module_path / L"fonts" / L"SourceHanSansSC-Semibold.ttf";
    std::vector<std::filesystem::path> translation_paths{
        module_path / L"translations" / L"translations_zh_CN.tsv"};
    const auto detailed_path = module_path / L"translations" / L"translations_zh_CN_detailed.tsv";
    if (std::filesystem::is_regular_file(detailed_path)) {
        translation_paths.push_back(detailed_path);
    }
    auto codepoints = zh::collect_codepoints(translation_paths);
    for (char32_t codepoint = 0x20; codepoint <= 0x7E; ++codepoint) {
        codepoints.insert(codepoint);
    }
    auto next_bridge = std::make_unique<FontBridge>(codepoints);

    std::ifstream font_file(font_path, std::ios::binary);
    if (!font_file) {
            throw std::runtime_error("cannot open Source Han Sans Semibold font");
    }
    const std::vector<unsigned char> font_bytes{
        std::istreambuf_iterator<char>(font_file), std::istreambuf_iterator<char>()};
    static_assert(sizeof(int) == sizeof(char32_t));
    static_assert(sizeof(P::stbtt_packedchar) == sizeof(stbtt_packedchar));
    static_assert(sizeof(P::font_info) == 184);

    std::vector<int> packed_codepoints;
    packed_codepoints.reserve(next_bridge->glyph_map.size());
    for (std::size_t slot = 0; slot < next_bridge->glyph_map.size(); ++slot) {
        packed_codepoints.push_back(static_cast<int>(
            *next_bridge->glyph_map.codepoint(static_cast<std::uint16_t>(slot))));
    }

    stbtt_fontinfo source_font{};
    if (stbtt_InitFont(&source_font, font_bytes.data(),
                       stbtt_GetFontOffsetForIndex(font_bytes.data(), 0)) == 0) {
        throw std::runtime_error("stb_truetype could not initialize Source Han Sans Semibold");
    }
    for (const auto codepoint : codepoints) {
        if (codepoint >= 0x20 && stbtt_FindGlyphIndex(&source_font, static_cast<int>(codepoint)) == 0) {
            char missing[48]{};
            std::snprintf(missing, sizeof(missing), "font has no glyph for U+%04X\r\n",
                          static_cast<unsigned int>(codepoint));
            WriteLog(missing);
        }
    }
    std::vector<std::vector<stbtt_packedchar>> packed_chars(
        4, std::vector<stbtt_packedchar>(packed_codepoints.size()));
    std::array<stbtt_pack_range, 4> ranges{};
    const std::array<unsigned int, 4> oversampling{2, 2, 1, 1};
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        ranges[i].font_size = sizes[i] * 1.10f;
        ranges[i].array_of_unicode_codepoints = packed_codepoints.data();
        ranges[i].num_chars = static_cast<int>(packed_codepoints.size());
        ranges[i].chardata_for_range = packed_chars[i].data();
    }

    std::vector<unsigned char> bitmap(static_cast<std::size_t>(atlas_width) * atlas_height);
    stbtt_pack_context pack_context{};
    if (stbtt_PackBegin(&pack_context, bitmap.data(), atlas_width, atlas_height, 0, 1, nullptr) == 0) {
        throw std::runtime_error("stb_truetype could not initialize the shared atlas");
    }
    int pack_ok = 1;
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        stbtt_PackSetOversampling(&pack_context, oversampling[i], oversampling[i]);
        pack_ok &= stbtt_PackFontRanges(&pack_context, font_bytes.data(), 0, &ranges[i], 1);
    }
    stbtt_PackEnd(&pack_context);
    if (pack_ok == 0) {
        throw std::runtime_error("Source Han Sans Semibold does not fit the shared game atlas");
    }
    if (!zh::repack_atlas_for_fixed_game_uv(atlas_width, atlas_height, bitmap, packed_chars,
                                            std::vector<unsigned int>(oversampling.begin(), oversampling.end()))) {
        throw std::runtime_error("glyphs do not fit the UV-aligned shared game atlas");
    }

    auto* game_fonts = static_cast<P::font_info*>(fonts);
    std::array<std::vector<P::stbtt_packedchar>, 4> converted_chars;
    std::array<std::vector<P::stbtt_packedchar>, 4> game_char_tables;
    for (std::size_t font_index = 0; font_index < 4; ++font_index) {
        auto& game_font = game_fonts[font_index];
        if (game_font.char_data == nullptr || game_font.texture == 0) {
            throw std::runtime_error("game font initialization returned an empty atlas record");
        }
        converted_chars[font_index].resize(zh::GlyphMap::capacity);
        game_char_tables[font_index].resize(1024);
        std::vector<float> advances(next_bridge->glyph_map.size());
        for (std::size_t slot = 0; slot < next_bridge->glyph_map.size(); ++slot) {
            const auto& packed = packed_chars[font_index][slot];
            converted_chars[font_index][slot] = P::stbtt_packedchar{
                static_cast<unsigned short>(packed.x0 / 2), static_cast<unsigned short>(packed.y0 / 2),
                static_cast<unsigned short>(packed.x1 / 2), static_cast<unsigned short>(packed.y1 / 2),
                packed.xoff, packed.yoff,
                packed.xadvance, packed.xoff2, packed.yoff2};
            advances[slot] = packed.xadvance;
            const auto codepoint = *next_bridge->glyph_map.codepoint(static_cast<std::uint16_t>(slot));
            if (codepoint < 0x80) {
                game_char_tables[font_index][static_cast<std::size_t>(codepoint)] =
                    converted_chars[font_index][slot];
            }
        }
        next_bridge->fonts[font_index].size = sizes[font_index];
        next_bridge->fonts[font_index].game_char_data = game_font.char_data;
        next_bridge->fonts[font_index].tokens = std::make_unique<zh::LegacyGlyphTokens>(
            next_bridge->glyph_map, advances);
        auto& draw_table = next_bridge->fonts[font_index].draw_table;
        std::copy_n(game_font.char_data, draw_table_prefix,
                    draw_table.begin() + draw_table_prefix);
        for (std::size_t slot = 0; slot < next_bridge->glyph_map.size(); ++slot) {
            const auto codepoint = *next_bridge->glyph_map.codepoint(static_cast<std::uint16_t>(slot));
            if (codepoint < 0x80) {
                continue;
            }
            const auto token = next_bridge->fonts[font_index].tokens->token(codepoint);
            if (token) {
                draw_table[draw_table_prefix + token->token_slot] = converted_chars[font_index][slot];
            }
        }
        for (std::uint8_t trail = 1; trail <= zh::LegacyGlyphTokens::max_glyphs_per_row; ++trail) {
            draw_table[draw_table_prefix - 64 + trail].xadvance = 0.0f;
        }
        draw_table[draw_table_prefix + '\t'].xadvance = 0.0f;
        const auto& lead_advances = next_bridge->fonts[font_index].tokens->lead_advances();
        for (std::size_t row = 0; row < lead_advances.size(); ++row) {
            draw_table[zh::LegacyGlyphTokens::first_lead_row + row].xadvance = lead_advances[row];
        }
    }

    std::array<unsigned int, 4> uploaded_textures{};
    std::size_t uploaded_count = 0;
    WriteLog("shared atlas packed; uploading game font texture\r\n");
    GLint max_texture_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size);
    if (max_texture_size < atlas_width || max_texture_size < atlas_height) {
        throw std::runtime_error("OpenGL texture limit is smaller than the font atlas");
    }
    while (glGetError() != GL_NO_ERROR) {
    }
    GLint previous_unpack_alignment = 4;
    GLint previous_texture = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previous_unpack_alignment);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    try {
        for (std::size_t i = 0; i < 4; ++i) {
            const auto texture = game_fonts[i].texture;
            if (std::find(uploaded_textures.begin(), uploaded_textures.begin() + uploaded_count, texture) !=
                uploaded_textures.begin() + uploaded_count) {
                continue;
            }
            uploaded_textures[uploaded_count++] = texture;
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, atlas_internal_format_r8, atlas_width, atlas_height, 0, GL_RED,
                         GL_UNSIGNED_BYTE, bitmap.data());
            GLint uploaded_width = 0;
            GLint uploaded_height = 0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &uploaded_width);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &uploaded_height);
            if (glGetError() != GL_NO_ERROR || uploaded_width != atlas_width ||
                uploaded_height != atlas_height) {
                throw std::runtime_error("OpenGL font atlas upload failed");
            }
        }
    } catch (...) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, previous_unpack_alignment);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous_texture));
        throw;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, previous_unpack_alignment);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous_texture));
    WriteLog("font atlas upload complete\r\n");

    for (std::size_t i = 0; i < 4; ++i) {
        std::copy(game_char_tables[i].begin(), game_char_tables[i].end(), game_fonts[i].char_data);
        game_fonts[i].size = sizes[i];
    }
    font_bridge = std::move(next_bridge);

    char details[192]{};
    std::snprintf(details, sizeof(details), "font bridge active; glyphs=%u atlas=%dx%d textures=%u sizes=%d,%d,%d,%d\r\n",
              static_cast<unsigned int>(font_bridge->glyph_map.size()), atlas_width, atlas_height,
              static_cast<unsigned int>(uploaded_count),
              static_cast<int>(sizes[0] * 100.0f), static_cast<int>(sizes[1] * 100.0f),
              static_cast<int>(sizes[2] * 100.0f), static_cast<int>(sizes[3] * 100.0f));
    WriteLog(details);
}

void OnInitFonts(void* fonts, char* font_data, float* sizes, int count) {
    char details[160]{};
    const int size0 = sizes != nullptr && count > 0 ? static_cast<int>(sizes[0] * 100.0f) : 0;
    const int size1 = sizes != nullptr && count > 1 ? static_cast<int>(sizes[1] * 100.0f) : 0;
    const int size2 = sizes != nullptr && count > 2 ? static_cast<int>(sizes[2] * 100.0f) : 0;
    const int size3 = sizes != nullptr && count > 3 ? static_cast<int>(sizes[3] * 100.0f) : 0;
    std::snprintf(details, sizeof(details), "init_fonts reached; count=%d sizes_x100=%d,%d,%d,%d\r\n",
              count, size0, size1, size2, size3);
    WriteLog(details);
    AcquireSRWLockExclusive(&font_bridge_lock);
    try {
        original_init_fonts(fonts, font_data, sizes, count);
    } catch (...) {
        font_bridge.reset();
        WriteLog("game font initialization threw an exception\r\n");
        ReleaseSRWLockExclusive(&font_bridge_lock);
        return;
    }
    if (InterlockedCompareExchange(&hooks_ready, 0, 0) == 0) {
        ReleaseSRWLockExclusive(&font_bridge_lock);
        return;
    }
    WriteLog("original init_fonts returned; building shared atlas\r\n");
    try {
        InitializeFontBridge(fonts, font_data, sizes, count);
    } catch (const std::exception& error) {
        font_bridge.reset();
        WriteLog("font bridge disabled: ");
        WriteLog(error.what());
        WriteLog("\r\n");
        original_init_fonts(fonts, font_data, sizes, count);
    } catch (...) {
        font_bridge.reset();
        WriteLog("font bridge disabled by an unknown initialization error; restoring game fonts\r\n");
        original_init_fonts(fonts, font_data, sizes, count);
    }
    ReleaseSRWLockExclusive(&font_bridge_lock);
}

void OnLoadTranslations(char* path) {
    if (InterlockedCompareExchange(&hooks_ready, 0, 0) == 0) {
        original_load_translations(path);
        return;
    }
    SharedBridgeLock bridge_lock(&font_bridge_lock);
    const char* filename = path;
    if (filename != nullptr) {
        const char* slash = std::strrchr(filename, '/');
        const char* backslash = std::strrchr(filename, '\\');
        const char* separator = slash == nullptr ? backslash :
            (backslash == nullptr || slash > backslash ? slash : backslash);
        filename = separator == nullptr ? filename : separator + 1;
    }
    if (filename == nullptr || _stricmp(filename, "translations.tsv") != 0) {
        original_load_translations(path);
        return;
    }
    if (font_bridge == nullptr) {
        WriteLog("font bridge unavailable; keeping the game's translation path\r\n");
        original_load_translations(path);
        return;
    }

    std::filesystem::path translation_path;
    try {
        translation_path = GetTranslationTablePath();
        if (!std::filesystem::is_regular_file(translation_path)) {
            throw std::runtime_error("selected Chinese TSV is missing");
        }
    } catch (const std::exception& error) {
        WriteLog("Chinese translation load failed; using game path: ");
        WriteLog(error.what());
        WriteLog("\r\n");
        original_load_translations(path);
        return;
    }
    std::string merged_path_string;
    bool merge_succeeded = false;
    try {
        const auto english_path = GamePathFromAnsi(path);
        if (!std::filesystem::is_regular_file(english_path) ||
            !std::filesystem::is_regular_file(translation_path)) {
            throw std::runtime_error("English or Chinese translation source is unavailable");
        }
        std::filesystem::path merged_path = module_path / L"translations" / L"merged_runtime.tsv";
        try {
            merged_path_string = GetGamePath(module_path / L"translations") + "\\merged_runtime.tsv";
        } catch (const std::exception&) {
            const auto fallback_name = L"PrimordialisZH_merged_runtime_" +
                std::to_wstring(GetCurrentProcessId()) + L".tsv";
            merged_path = std::filesystem::current_path() / fallback_name;
            merged_path_string = "PrimordialisZH_merged_runtime_" +
                std::to_string(GetCurrentProcessId()) + ".tsv";
        }
        auto temporary_path = merged_path;
        temporary_path += L".tmp";
        std::ifstream english_file(english_path, std::ios::binary);
        std::ifstream localized_file(translation_path, std::ios::binary);
        if (!english_file || !localized_file) {
            throw std::runtime_error("translation source could not be opened");
        }
        std::ofstream merged_file(temporary_path, std::ios::binary | std::ios::trunc);
        if (!merged_file) {
            throw std::runtime_error("translation output could not be opened");
        }
        zh::merge_translation_tables(english_file, localized_file, merged_file);
        merged_file.flush();
        merged_file.close();
        if (!merged_file || !MoveFileExW(temporary_path.c_str(), merged_path.c_str(),
                                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            throw std::runtime_error("merged translation table could not be written");
        }
        merge_succeeded = true;
    } catch (const std::exception& error) {
        WriteLog("English fallback merge unavailable; using game path: ");
        WriteLog(error.what());
        WriteLog("\r\n");
    } catch (...) {
        WriteLog("English fallback merge unavailable because of an unknown error\r\n");
    }
    if (merge_succeeded) {
        original_load_translations(merged_path_string.data());
        WriteLog("loaded Chinese translations with English fallback: ");
        WriteLog(merged_path_string.c_str());
    } else {
        original_load_translations(path);
    }
    WriteLog("\r\n");
}

void OnDrawText(char* text, float x, float y, P::real_4* color, P::real_2 size,
                P::font_info* font, P::text_params* params) {
    if (InterlockedCompareExchange(&hooks_ready, 0, 0) == 0) {
        original_draw_text(text, x, y, color, size, font, params);
        return;
    }
    SharedBridgeLock bridge_lock(&font_bridge_lock);
    P::font_info call_font{};
    const char* call_text = text;
    bool prepared = false;
    try {
        prepared = PrepareLegacyCall(font, text, call_font, call_text);
    } catch (...) {
        WriteLog("draw_text conversion failed; forwarding ASCII fallback\r\n");
    }
    if (prepared) {
        original_draw_text(const_cast<char*>(call_text), x, y, color, size, &call_font, params);
    } else if (HasHighBytes(text)) {
        try {
            auto fallback = MakeAsciiFallback(text);
            original_draw_text(fallback.data(), x, y, color, size, font, params);
        } catch (...) {
            original_draw_text(text, x, y, color, size, font, params);
        }
    } else {
        original_draw_text(text, x, y, color, size, font, params);
    }
}

P::real_2 OnGetTextSize(char* text, P::font_info* font, P::text_params* params) {
    if (InterlockedCompareExchange(&hooks_ready, 0, 0) == 0) {
        return original_get_text_size(text, font, params);
    }
    SharedBridgeLock bridge_lock(&font_bridge_lock);
    P::font_info call_font{};
    const char* call_text = text;
    bool prepared = false;
    try {
        prepared = PrepareLegacyCall(font, text, call_font, call_text);
    } catch (...) {
        WriteLog("text measurement conversion failed; forwarding ASCII fallback\r\n");
    }
    if (prepared) {
        const auto result = original_get_text_size(const_cast<char*>(call_text), &call_font, params);
        return result;
    } else if (HasHighBytes(text)) {
        if (InterlockedCompareExchange(&fallback_logged, 1, 0) == 0) {
            WriteLog("Unicode fallback used because font bridge is unavailable or text contains an unmapped codepoint\r\n");
        }
        try {
            auto fallback = MakeAsciiFallback(text);
            const auto result = original_get_text_size(fallback.data(), font, params);
            return result;
        } catch (...) {
            return original_get_text_size(text, font, params);
        }
    }
    const auto result = original_get_text_size(text, font, params);
    return result;
}

}

extern "C" __declspec(dllexport)
void Initialise(NucleusPrefix* api, const char* path, const char*) {
    static_cast<void>(path);
    try {
        module_path = GetModuleDirectory();
    } catch (const std::exception& error) {
        WriteLog("cannot locate mod files: ");
        WriteLog(error.what());
        WriteLog("\r\n");
        return;
    }
    StartLogSession();
    WriteLog("Initialise reached\r\n");

    if (api == nullptr || api->ResolveSymbol == nullptr || api->CreateHook == nullptr) {
        WriteLog("Nucleus symbol or hook API unavailable\r\n");
        return;
    }
    if (!IsSupportedGameBuild()) {
        WriteLog("unsupported game build; font bridge hooks were not installed\r\n");
        return;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        reinterpret_cast<const unsigned char*>(dos) + dos->e_lfanew);
    const bool avx = nt->FileHeader.TimeDateStamp == 0xFC279CAB;
    const DWORD_PTR image_base = reinterpret_cast<DWORD_PTR>(GetModuleHandleW(nullptr));
    const std::array<std::pair<const char*, DWORD_PTR>, 4> expected_symbols{{
        {"init_fonts", avx ? 0x414F0 : 0x42690},
        {"load_translations", avx ? 0x69BD0 : 0x69D30},
        {"draw_text", avx ? 0x4A010 : 0x4ADC0},
        {"get_text_size", avx ? 0x49D30 : 0x4AA60},
    }};
    for (const auto& [name, rva] : expected_symbols) {
        if (reinterpret_cast<DWORD_PTR>(api->ResolveSymbol(name)) != image_base + rva) {
            WriteLog("game symbol address mismatch; hooks were not installed\r\n");
            return;
        }
    }

    original_init_fonts = reinterpret_cast<InitFontsFn>(
        api->CreateHook("init_fonts", reinterpret_cast<void*>(&OnInitFonts)));
    WriteLog(original_init_fonts == nullptr ? "init_fonts hook failed\r\n"
                                            : "init_fonts hook installed\r\n");

    original_load_translations = reinterpret_cast<LoadTranslationsFn>(
        api->CreateHook("load_translations", reinterpret_cast<void*>(&OnLoadTranslations)));
    WriteLog(original_load_translations == nullptr ? "load_translations hook failed\r\n"
                                                   : "load_translations hook installed\r\n");

    original_draw_text = reinterpret_cast<DrawTextFn>(
        api->CreateHook("draw_text", reinterpret_cast<void*>(&OnDrawText)));
    WriteLog(original_draw_text == nullptr ? "draw_text hook failed\r\n"
                                           : "draw_text hook installed\r\n");

    original_get_text_size = reinterpret_cast<GetTextSizeFn>(
        api->CreateHook("get_text_size", reinterpret_cast<void*>(&OnGetTextSize)));
    WriteLog(original_get_text_size == nullptr ? "get_text_size hook failed\r\n"
                                               : "get_text_size hook installed\r\n");

    if (original_init_fonts == nullptr || original_load_translations == nullptr ||
        original_draw_text == nullptr || original_get_text_size == nullptr) {
        WriteLog("required hook setup incomplete; installed hooks will forward unchanged\r\n");
        return;
    }
    InterlockedExchange(&hooks_ready, 1);
    WriteLog("required hooks ready\r\n");
}
