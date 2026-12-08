#include "iso9660.h"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace {

uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t readLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) |
           (static_cast<uint16_t>(p[1]) << 8);
}

std::string trimSpaces(const char* data, size_t len) {
    std::string s(data, len);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) {
        s.pop_back();
    }
    return s;
}

}  // namespace

IsoBootInfo Iso9660Reader::inspect(const std::string& isoPath) const {
    IsoBootInfo info;
    std::ifstream file(isoPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        info.error = "Unable to open ISO file: " + isoPath;
        return info;
    }

    info.fileSizeBytes = static_cast<uint64_t>(file.tellg());
    if (info.fileSizeBytes < 18 * SECTOR_SIZE) {
        info.error = "File too small to be a valid ISO-9660 image.";
        return info;
    }

    std::vector<uint8_t> sector(SECTOR_SIZE);
    for (uint32_t lba = 16; lba < 32; ++lba) {
        file.seekg(static_cast<std::streamoff>(lba) * SECTOR_SIZE, std::ios::beg);
        file.read(reinterpret_cast<char*>(sector.data()), SECTOR_SIZE);
        if (!file) {
            break;
        }

        if (std::memcmp(sector.data() + 1, "CD001", 5) != 0) {
            continue;
        }

        uint8_t type = sector[0];
        if (type == 1) {
            // Primary Volume Descriptor
            info.validIso = true;
            info.volumeId = trimSpaces(reinterpret_cast<const char*>(sector.data() + 40), 32);
        } else if (type == 0) {
            // Boot Record Volume Descriptor
            if (std::memcmp(sector.data() + 7, "EL TORITO SPECIFICATION", 23) == 0) {
                info.bootCatalogLba = readLe32(sector.data() + 0x47);
            }
        } else if (type == 255) {
            // Volume Descriptor Set Terminator
            break;
        }
    }

    if (!info.validIso) {
        info.error = "Missing ISO-9660 Primary Volume Descriptor (CD001).";
        return info;
    }

    if (info.bootCatalogLba > 0) {
        std::vector<uint8_t> catalog;
        if (readSectors(isoPath, info.bootCatalogLba, 1, catalog) && catalog.size() >= 64) {
            // Validation Entry (bytes 0..31): Header ID == 0x01, key bytes 0x55 0xAA at 30..31
            if (catalog[0] == 0x01 && catalog[30] == 0x55 && catalog[31] == 0xAA) {
                // Initial/Default Entry (bytes 32..63): Boot Indicator == 0x88
                if (catalog[32] == 0x88) {
                    info.bootable = true;
                    info.mediaType = catalog[33] & 0x0F;
                    info.bootSectorCount = readLe16(catalog.data() + 38);
                    info.bootImageLba = readLe32(catalog.data() + 40);
                }
            }
        }
    }

    return info;
}

bool Iso9660Reader::readSectors(const std::string& isoPath, uint32_t lba, uint32_t count, std::vector<uint8_t>& out) const {
    std::ifstream file(isoPath, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    out.resize(static_cast<size_t>(count) * SECTOR_SIZE);
    file.seekg(static_cast<std::streamoff>(lba) * SECTOR_SIZE, std::ios::beg);
    file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(file);
}
