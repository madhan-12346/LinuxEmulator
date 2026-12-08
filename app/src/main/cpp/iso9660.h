#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct IsoBootInfo {
    bool validIso = false;
    bool bootable = false;
    std::string volumeId;
    uint64_t fileSizeBytes = 0;
    uint32_t bootCatalogLba = 0;
    uint32_t bootImageLba = 0;
    uint16_t bootSectorCount = 0;
    uint8_t mediaType = 0;
    std::string error;
};

class Iso9660Reader {
public:
    static constexpr uint32_t SECTOR_SIZE = 2048;

    IsoBootInfo inspect(const std::string& isoPath) const;
    bool readSectors(const std::string& isoPath, uint32_t lba, uint32_t count, std::vector<uint8_t>& out) const;
};
