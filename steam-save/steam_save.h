#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ffx::steam_save {

inline constexpr std::size_t kSaveSize = 0x6900;
inline constexpr std::size_t kChecksumStart = 0x40;
inline constexpr std::size_t kChecksumEnd = 0x64F8;  // Exclusive.
inline constexpr std::size_t kHeaderChecksumOffset = 0x1A;  // Little-endian copy.
inline constexpr std::size_t kCoreChecksumOffset = 0x64F4;    // Little-endian copy in the covered range.

enum class ValidationStatus {
    valid,
    invalid_size,
    header_checksum_mismatch,
    core_checksum_mismatch,
    both_checksums_mismatch,
};

namespace detail {

consteval std::array<std::uint16_t, 256> make_crc_table() {
    std::array<std::uint16_t, 256> table{};
    for (std::uint16_t index = 0; index < table.size(); ++index) {
        std::uint16_t remainder = static_cast<std::uint16_t>(index << 8);
        for (int bit = 0; bit < 8; ++bit) {
            const auto shifted = static_cast<std::uint32_t>(remainder) << 1;
            if ((remainder & 0x8000U) != 0) {
                remainder = static_cast<std::uint16_t>(shifted ^ 0x1021U);
            } else {
                remainder = static_cast<std::uint16_t>(shifted);
            }
        }
        table[index] = remainder;
    }

    // The save format's CRC table has its final entry cleared.
    table.back() = 0;
    return table;
}

inline constexpr auto kCrcTable = make_crc_table();

inline constexpr std::uint16_t read_u16_little_endian(std::span<const std::uint8_t> bytes,
                                                       std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1]) << 8);
}

}  // namespace detail

inline constexpr ValidationStatus validate(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != kSaveSize) {
        return ValidationStatus::invalid_size;
    }

    // Process [0x40, 0x64F8), substituting zero for the CRC stored at 0x64F4.
    std::uint16_t checksum = 0xFFFF;
    for (std::size_t offset = kChecksumStart; offset < kChecksumEnd; ++offset) {
        const bool checksum_storage = offset >= kCoreChecksumOffset &&
                                     offset < kCoreChecksumOffset + sizeof(std::uint16_t);
        const auto value = checksum_storage ? std::uint8_t{0} : bytes[offset];
        const auto table_index = static_cast<std::uint8_t>((checksum >> 8) ^ value);
        checksum = static_cast<std::uint16_t>((checksum << 8) ^ detail::kCrcTable[table_index]);
    }
    checksum ^= 0xFFFF;

    const bool header_matches =
        detail::read_u16_little_endian(bytes, kHeaderChecksumOffset) == checksum;
    const bool core_matches = detail::read_u16_little_endian(bytes, kCoreChecksumOffset) == checksum;
    if (!header_matches && !core_matches) {
        return ValidationStatus::both_checksums_mismatch;
    }
    if (!header_matches) {
        return ValidationStatus::header_checksum_mismatch;
    }
    if (!core_matches) {
        return ValidationStatus::core_checksum_mismatch;
    }
    return ValidationStatus::valid;
}

}  // namespace ffx::steam_save
