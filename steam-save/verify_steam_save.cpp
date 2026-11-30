#include "steam_save.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <string_view>
#include <system_error>

namespace {

struct Counts {
    std::size_t scanned = 0;
    std::size_t valid = 0;
    std::size_t invalid_size = 0;
    std::size_t header_checksum_mismatch = 0;
    std::size_t core_checksum_mismatch = 0;
    std::size_t both_checksums_mismatch = 0;
    std::size_t unreadable = 0;
};

template <typename Character>
bool is_numbered_save_name(std::basic_string_view<Character> name) {
    const auto equals_ascii = [](Character value, char expected) {
        return value == static_cast<Character>(expected) ||
               value == static_cast<Character>(expected >= 'a' && expected <= 'z'
                                                    ? expected - 'a' + 'A'
                                                    : expected);
    };
    if (name.size() != 7 || !equals_ascii(name[0], 'f') || !equals_ascii(name[1], 'f') ||
        !equals_ascii(name[2], 'x') || !equals_ascii(name[3], '_')) {
        return false;
    }
    for (std::size_t index = 4; index < name.size(); ++index) {
        if (name[index] < static_cast<Character>('0') || name[index] > static_cast<Character>('9')) {
            return false;
        }
    }
    return true;
}

enum class FileReadStatus { valid, invalid_size, unreadable };

FileReadStatus read_save(const std::filesystem::path& path,
                         std::array<std::uint8_t, ffx::steam_save::kSaveSize>& bytes) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error) {
        return FileReadStatus::unreadable;
    }
    if (size != bytes.size()) {
        return FileReadStatus::invalid_size;
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return FileReadStatus::unreadable;
    }
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(bytes.size())) {
        return FileReadStatus::unreadable;
    }
    const auto next = stream.peek();
    if (stream.bad()) {
        return FileReadStatus::unreadable;
    }
    return next == std::char_traits<char>::eof() ? FileReadStatus::valid : FileReadStatus::invalid_size;
}

void count_result(Counts& counts, ffx::steam_save::ValidationStatus status) {
    switch (status) {
    case ffx::steam_save::ValidationStatus::valid:
        ++counts.valid;
        break;
    case ffx::steam_save::ValidationStatus::invalid_size:
        ++counts.invalid_size;
        break;
    case ffx::steam_save::ValidationStatus::header_checksum_mismatch:
        ++counts.header_checksum_mismatch;
        break;
    case ffx::steam_save::ValidationStatus::core_checksum_mismatch:
        ++counts.core_checksum_mismatch;
        break;
    case ffx::steam_save::ValidationStatus::both_checksums_mismatch:
        ++counts.both_checksums_mismatch;
        break;
    }
}

void print_counts(const Counts& counts) {
    std::cout << "numbered_saves=" << counts.scanned << '\n'
              << "valid=" << counts.valid << '\n'
              << "invalid_size=" << counts.invalid_size << '\n'
              << "header_checksum_mismatch=" << counts.header_checksum_mismatch << '\n'
              << "core_checksum_mismatch=" << counts.core_checksum_mismatch << '\n'
              << "both_checksums_mismatch=" << counts.both_checksums_mismatch << '\n'
              << "unreadable=" << counts.unreadable << '\n';
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[]) {
#else
int main(int argc, char* argv[]) {
#endif
    if (argc != 2) {
        std::cerr << "Usage: verify_steam_save <save-directory>\n";
        return 2;
    }

    const std::filesystem::path directory(argv[1]);
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error) || error) {
        std::cerr << "The input is not an accessible directory.\n";
        return 2;
    }

    Counts counts;
    std::filesystem::directory_iterator entry(directory, error);
    if (error) {
        std::cerr << "The input directory cannot be read.\n";
        return 2;
    }

    const std::filesystem::directory_iterator end;
    while (entry != end) {
        const auto item = *entry;
        const auto name = item.path().filename().native();
        if (is_numbered_save_name(std::basic_string_view<typename decltype(name)::value_type>(name))) {
            std::error_code type_error;
            const bool is_regular_file = item.is_regular_file(type_error);
            if (type_error) {
                ++counts.scanned;
                ++counts.unreadable;
            } else if (is_regular_file) {
                ++counts.scanned;
                std::array<std::uint8_t, ffx::steam_save::kSaveSize> bytes{};
                const auto read_status = read_save(item.path(), bytes);
                if (read_status == FileReadStatus::unreadable) {
                    ++counts.unreadable;
                } else if (read_status == FileReadStatus::invalid_size) {
                    ++counts.invalid_size;
                } else {
                    count_result(counts, ffx::steam_save::validate(std::span<const std::uint8_t>(bytes)));
                }
            }
        }

        entry.increment(error);
        if (error) {
            std::cerr << "The input directory could not be fully scanned.\n";
            return 2;
        }
    }

    print_counts(counts);
    if (counts.scanned == 0) {
        std::cerr << "No numbered FFX saves were found.\n";
        return 2;
    }

    return counts.valid == counts.scanned ? 0 : 1;
}
