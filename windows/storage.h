// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <winioctl.h>
#include <string>
#include <vector>
#include "fat32.h"

struct Handle {
    HANDLE value;
    explicit Handle(HANDLE handle) : value(handle) {}
    ~Handle() { if (*this) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return value != INVALID_HANDLE_VALUE; }
};

struct Card {
    wchar_t letter;
    std::wstring volume, name;
    DWORD disk, serial, sector;
    uint64_t start, size;
    bool operator==(const Card&) const = default;
};

inline DWORD control(HANDLE handle, DWORD code, void* output = nullptr, DWORD size = 0) {
    DWORD returned{};
    if (!DeviceIoControl(handle, code, nullptr, 0, output, size, &returned, nullptr))
        throw GetLastError();
    return returned;
}

inline DISK_EXTENT extent(HANDLE volume) {
    VOLUME_DISK_EXTENTS extents{};
    if (control(volume, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &extents, sizeof extents) < sizeof extents ||
        extents.NumberOfDiskExtents != 1 || extents.Extents[0].StartingOffset.QuadPart <= 0 ||
        extents.Extents[0].ExtentLength.QuadPart <= 0)
        throw L"A unidade não corresponde a uma partição simples.";
    return extents.Extents[0];
}

inline std::wstring volumeName(wchar_t letter) {
    const wchar_t root[]{letter, L':', L'\\', 0};
    wchar_t name[MAX_PATH]{};
    if (!GetVolumeNameForVolumeMountPointW(root, name, MAX_PATH))
        throw GetLastError();
    std::wstring path(name);
    path.pop_back(); // CreateFile requires the volume GUID path without its trailing separator.
    return path;
}

inline DWORD systemDisk() {
    wchar_t directory[MAX_PATH]{};
    if (!GetWindowsDirectoryW(directory, MAX_PATH) || directory[1] != L':')
        throw L"Não foi possível identificar o disco do Windows.";
    const auto path = volumeName(directory[0]);
    Handle handle(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr));
    if (!handle)
        throw GetLastError();
    return extent(handle.value).DiskNumber;
}

inline bool singlePartition(HANDLE disk, const DISK_EXTENT& target) {
    alignas(DRIVE_LAYOUT_INFORMATION_EX) std::array<BYTE, 32768> buffer{};
    const DWORD returned = control(disk, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, buffer.data(),
        static_cast<DWORD>(buffer.size()));
    const auto* layout = reinterpret_cast<const DRIVE_LAYOUT_INFORMATION_EX*>(buffer.data());
    const auto header = FIELD_OFFSET(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry);
    if (returned < header || layout->PartitionCount > (returned - header) / sizeof(PARTITION_INFORMATION_EX))
        return false;

    // GPT's optional EFI partition may coexist with the one data partition.
    static constexpr GUID efi{0xc12a7328, 0xf81f, 0x11d2, {0xba,0x4b,0x00,0xa0,0xc9,0x3e,0xc9,0x3b}};
    static constexpr GUID basic{0xebd0a0a2, 0xb9e5, 0x4433, {0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7}};
    bool matched = false;
    for (DWORD i = 0; i < layout->PartitionCount; ++i) {
        const auto& p = layout->PartitionEntry[i];
        if (!p.PartitionLength.QuadPart || (p.PartitionStyle == PARTITION_STYLE_MBR && !p.Mbr.PartitionType))
            continue;
        if (p.PartitionStyle == PARTITION_STYLE_GPT && IsEqualGUID(p.Gpt.PartitionType, efi))
            continue;
        if (p.PartitionStyle == PARTITION_STYLE_GPT && !IsEqualGUID(p.Gpt.PartitionType, basic))
            return false;
        if (p.PartitionStyle != PARTITION_STYLE_MBR && p.PartitionStyle != PARTITION_STYLE_GPT)
            return false;
        if (matched || p.StartingOffset.QuadPart != target.StartingOffset.QuadPart ||
            p.PartitionLength.QuadPart != target.ExtentLength.QuadPart)
            return false;
        matched = true;
    }
    return matched;
}

inline Card inspect(wchar_t letter, DWORD windowsDisk) {
    const wchar_t root[]{letter, L':', L'\\', 0};
    const UINT type = GetDriveTypeW(root);
    if (type != DRIVE_REMOVABLE && type != DRIVE_FIXED)
        throw L"Unidade incompatível.";
    const auto path = volumeName(letter);
    Handle volume(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr));
    if (!volume)
        throw GetLastError();
    const auto part = extent(volume.value);
    if (part.DiskNumber == windowsDisk)
        throw L"O disco do Windows está protegido.";

    const std::wstring physical = L"\\\\.\\PhysicalDrive" + std::to_wstring(part.DiskNumber);
    Handle disk(CreateFileW(physical.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr));
    if (!disk)
        throw GetLastError();
    alignas(STORAGE_DEVICE_DESCRIPTOR) std::array<BYTE, 4096> buffer{};
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;
    DWORD returned{};
    if (!DeviceIoControl(disk.value, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof query,
            buffer.data(), static_cast<DWORD>(buffer.size()), &returned, nullptr))
        throw GetLastError();
    if (returned < FIELD_OFFSET(STORAGE_DEVICE_DESCRIPTOR, RawDeviceProperties))
        throw L"Identificação incompleta do dispositivo.";
    const auto bus = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(buffer.data())->BusType;
    if (bus != BusTypeSd && bus != BusTypeMmc && !(bus == BusTypeUsb && type == DRIVE_REMOVABLE))
        throw L"Leitor de cartão incompatível.";
    if (!singlePartition(disk.value, part))
        throw L"O cartão precisa ter uma única partição de dados.";
    control(disk.value, IOCTL_DISK_IS_WRITABLE);
    DISK_GEOMETRY geometry{};
    if (control(disk.value, IOCTL_DISK_GET_DRIVE_GEOMETRY, &geometry, sizeof geometry) != sizeof geometry ||
        (geometry.BytesPerSector != 512 && geometry.BytesPerSector != 4096))
        throw L"Tamanho de setor incompatível.";

    wchar_t label[MAX_PATH]{}, fs[32]{};
    DWORD serial{};
    if (!GetVolumeInformationW(root, label, MAX_PATH, &serial, nullptr, nullptr, fs, 32))
        throw GetLastError();
    if (_wcsicmp(fs, L"FAT") && _wcsicmp(fs, L"FAT32") && _wcsicmp(fs, L"exFAT"))
        throw L"O cartão precisa estar em FAT ou exFAT.";
    return {letter, path, *label ? label : L"Cartão removível", part.DiskNumber, serial, geometry.BytesPerSector,
        static_cast<uint64_t>(part.StartingOffset.QuadPart), static_cast<uint64_t>(part.ExtentLength.QuadPart)};
}

inline std::vector<Card> scan() {
    const DWORD protectedDisk = systemDisk();
    const DWORD letters = GetLogicalDrives();
    if (!letters)
        throw GetLastError();
    std::vector<Card> cards;
    for (unsigned i = 0; i < 26; ++i) {
        if (!(letters & (1UL << i)))
            continue;
        try { cards.push_back(inspect(static_cast<wchar_t>(L'A' + i), protectedDisk)); }
        catch (DWORD) {}
        catch (const wchar_t*) {}
    }
    return cards;
}

inline void sameExtent(HANDLE volume, const Card& selected) {
    const auto current = extent(volume);
    if (current.DiskNumber != selected.disk || static_cast<uint64_t>(current.StartingOffset.QuadPart) != selected.start ||
        static_cast<uint64_t>(current.ExtentLength.QuadPart) != selected.size)
        throw L"O cartão mudou ou foi removido.";
}

inline void formatCard(HANDLE volume, const Card& card, const fat32::Layout& layout) {
    if (!(inspect(card.letter, systemDisk()) == card))
        throw L"O cartão mudou ou foi removido.";
    sameExtent(volume, card);
    control(volume, FSCTL_LOCK_VOLUME);
    control(volume, FSCTL_DISMOUNT_VOLUME);
    control(volume, FSCTL_ALLOW_EXTENDED_DASD_IO);
    sameExtent(volume, card);
    struct Buffer {
        void* bytes = VirtualAlloc(nullptr, fat32::bufferSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        ~Buffer() { if (bytes) VirtualFree(bytes, 0, MEM_RELEASE); }
    } buffer;
    if (!buffer.bytes)
        throw GetLastError();
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    fat32::format(layout, now.dwLowDateTime ^ now.dwHighDateTime, static_cast<uint8_t*>(buffer.bytes),
        [&](uint64_t pos, uint32_t bytes) {
            LARGE_INTEGER seek{};
            seek.QuadPart = static_cast<LONGLONG>(pos);
            DWORD written{};
            if (!SetFilePointerEx(volume, seek, nullptr, FILE_BEGIN) ||
                !WriteFile(volume, buffer.bytes, bytes, &written, nullptr))
                throw GetLastError();
            if (written != bytes)
                throw L"Gravação incompleta no cartão.";
        }, [&] {
            if (!FlushFileBuffers(volume))
                throw GetLastError();
        });
}
