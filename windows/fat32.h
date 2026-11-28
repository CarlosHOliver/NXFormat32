// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace fat32 {
constexpr uint32_t reserved = 32;
constexpr uint32_t copies = 2;
constexpr uint32_t bufferSize = 1024 * 1024;

struct Layout {
    uint32_t sector, hidden, total, cluster, fat, firstData, clusters;
};

inline Layout plan(uint64_t length, uint32_t sector, uint64_t offset, int kib) {
    if ((sector != 512 && sector != 4096) || (kib != 32 && kib != 64) ||
        length % sector || offset % sector || length / sector > UINT32_MAX ||
        offset / sector > UINT32_MAX || length / sector <= reserved + copies)
        throw L"Geometria de partição incompatível com FAT32.";

    Layout layout{sector, static_cast<uint32_t>(offset / sector),
        static_cast<uint32_t>(length / sector), static_cast<uint32_t>(kib * 1024) / sector};
    uint32_t low = 1, high = (layout.total - reserved) / copies;
    while (low < high) {
        const uint32_t mid = low + (high - low) / 2;
        const uint32_t clusters = (layout.total - reserved - copies * mid) / layout.cluster;
        if (static_cast<uint64_t>(mid) * sector / 4 >= clusters + 2ULL)
            high = mid;
        else
            low = mid + 1;
    }
    layout.fat = low;
    layout.firstData = reserved + copies * low;
    layout.clusters = (layout.total - layout.firstData) / layout.cluster;
    if (layout.clusters < 65525 || layout.clusters > 0x0FFFFFEE)
        throw L"Capacidade incompatível com FAT32 e o tamanho de cluster escolhido.";
    return layout;
}

inline void put(uint8_t* bytes, unsigned offset, uint32_t value, unsigned width = 4) {
    for (unsigned i = 0; i < width; ++i)
        bytes[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}

// The caller provides an aligned buffer of bufferSize bytes and an exclusive volume writer.
template<class Write, class Flush>
void format(const Layout& l, uint32_t serial, uint8_t* bytes, Write write, Flush flush) {
    const uint64_t root = static_cast<uint64_t>(l.firstData) * l.sector;
    std::memset(bytes, 0, bufferSize);
    for (uint64_t pos = 0; pos < root;) {
        const auto count = static_cast<uint32_t>(std::min<uint64_t>(bufferSize, root - pos));
        write(pos, count);
        pos += count;
    }
    std::memcpy(bytes, "SWITCH     ", 11);
    bytes[11] = 8;
    write(root, l.cluster * l.sector);

    std::memset(bytes, 0, l.sector);
    put(bytes, 0, 0x0FFFFFF8);
    put(bytes, 4, 0xFFFFFFFF);
    put(bytes, 8, 0x0FFFFFFF);
    write(reserved * l.sector, l.sector);
    write(static_cast<uint64_t>(reserved + l.fat) * l.sector, l.sector);

    std::memset(bytes, 0, l.sector);
    put(bytes, 0, 0x41615252);
    put(bytes, 484, 0x61417272);
    put(bytes, 488, l.clusters - 1);
    put(bytes, 492, 3);
    put(bytes, 508, 0xAA550000);
    write(l.sector, l.sector);
    write(7 * l.sector, l.sector);

    std::memset(bytes, 0, l.sector);
    bytes[0] = 0xEB;
    bytes[1] = 0x58;
    bytes[2] = 0x90;
    std::memcpy(bytes + 3, "MSWIN4.1", 8);
    put(bytes, 11, l.sector, 2);
    bytes[13] = static_cast<uint8_t>(l.cluster);
    put(bytes, 14, reserved, 2);
    bytes[16] = copies;
    bytes[21] = 0xF8;
    put(bytes, 24, 63, 2);
    put(bytes, 26, 255, 2);
    put(bytes, 28, l.hidden);
    put(bytes, 32, l.total);
    put(bytes, 36, l.fat);
    put(bytes, 44, 2);
    put(bytes, 48, 1, 2);
    put(bytes, 50, 6, 2);
    bytes[64] = 0x80;
    bytes[66] = 0x29;
    put(bytes, 67, serial);
    std::memcpy(bytes + 71, "SWITCH     FAT32   ", 19);
    put(bytes, 510, 0xAA55, 2);
    write(6 * l.sector, l.sector);
    flush();
    write(0, l.sector);
    flush();
}
}
