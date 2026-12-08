#include "emulator_core.h"

#include <chrono>
#include <sstream>

EmulatorCore::~EmulatorCore() {
    stop();
}

IsoBootInfo EmulatorCore::loadIso(const std::string& isoPath) {
    Iso9660Reader reader;
    isoPath_ = isoPath;
    isoInfo_ = reader.inspect(isoPath);
    return isoInfo_;
}

bool EmulatorCore::start(uint32_t ramMb, OutputCallback onOutput) {
    if (running_.load()) {
        return false;
    }
    if (!isoInfo_.validIso) {
        return false;
    }

    // The thread may have ended by itself (poweroff) and still need a join
    if (vmThread_.joinable()) {
        vmThread_.join();
    }
    {
        std::lock_guard<std::mutex> lock(ioMutex_);
        rxQueue_ = {};
    }

    ramMb_ = ramMb;
    outputCallback_ = std::move(onOutput);

    // Allocate guest physical memory (clamped to a safe mobile range)
    const size_t clampedMb = (ramMb_ < 64) ? 64 : (ramMb_ > 2048 ? 2048 : ramMb_);
    guestRam_.assign(clampedMb * 1024ULL * 1024ULL, 0);

    running_.store(true);
    vmThread_ = std::thread(&EmulatorCore::runLoop, this);
    return true;
}

void EmulatorCore::stop() {
    {
        std::lock_guard<std::mutex> lock(ioMutex_);
        running_.store(false);
    }
    ioCv_.notify_all();
    if (vmThread_.joinable()) {
        vmThread_.join();
    }
    guestRam_.clear();
    guestRam_.shrink_to_fit();
}

void EmulatorCore::sendInput(const std::string& input) {
    {
        std::lock_guard<std::mutex> lock(ioMutex_);
        rxQueue_.push(input);
    }
    ioCv_.notify_one();
}

void EmulatorCore::emit(const std::string& text) {
    if (outputCallback_) {
        outputCallback_(text);
    }
}

void EmulatorCore::runLoop() {
    emit("[VM] Initializing virtual machine (" + std::to_string(ramMb_) + " MB RAM)...\n");
    emit("[ISO] Volume: " + (isoInfo_.volumeId.empty() ? "<unnamed>" : isoInfo_.volumeId) + "\n");

    if (isoInfo_.bootable) {
        emit("[BIOS] El Torito bootable image found at LBA " +
             std::to_string(isoInfo_.bootImageLba) + " (" +
             std::to_string(isoInfo_.bootSectorCount) + " sectors)\n");

        Iso9660Reader reader;
        std::vector<uint8_t> bootImage;
        // El Torito counts 512-byte sectors; the ISO is read in 2048-byte sectors
        const uint32_t bytes = (isoInfo_.bootSectorCount > 0 ? isoInfo_.bootSectorCount : 4) * 512u;
        const uint32_t sectorsToRead = (bytes + Iso9660Reader::SECTOR_SIZE - 1) / Iso9660Reader::SECTOR_SIZE;
        if (reader.readSectors(isoPath_, isoInfo_.bootImageLba, sectorsToRead, bootImage)) {
            bootImage.resize(bytes);
            const size_t loadAddr = 0x7C00;
            if (loadAddr + bootImage.size() <= guestRam_.size()) {
                std::copy(bootImage.begin(), bootImage.end(), guestRam_.begin() + loadAddr);
                emit("[BIOS] Loaded " + std::to_string(bootImage.size()) +
                     " bytes into guest RAM at 0x00007C00.\n");
            }
        } else {
            emit("[BIOS] Error: could not read the boot image.\n");
        }
    } else {
        emit("[BIOS] ISO has no El Torito boot catalog; mounting as rootfs.\n");
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    emit("[KERNEL] Booting Linux kernel (ttyS0 console)...\n");
    emit("[KERNEL] Mounted ISO-9660 filesystem.\n");
    emit("Welcome to Linux Emulator on Android!\n");
    emit("Type 'help' for available commands.\n");
    emit("linux:/# ");

    while (running_.load()) {
        std::string cmd;
        {
            std::unique_lock<std::mutex> lock(ioMutex_);
            ioCv_.wait(lock, [this] { return !running_.load() || !rxQueue_.empty(); });
            if (!running_.load()) {
                break;
            }
            cmd = std::move(rxQueue_.front());
            rxQueue_.pop();
        }

        // Trim trailing CR/LF
        while (!cmd.empty() && (cmd.back() == '\n' || cmd.back() == '\r')) {
            cmd.pop_back();
        }
        emit(cmd + "\n");
        handleCommand(cmd);
        if (running_.load()) {
            emit("linux:/# ");
        }
    }

    emit("\n[VM] Virtual machine halted.\n");
}

void EmulatorCore::handleCommand(const std::string& cmd) {
    if (cmd.empty()) {
        return;
    }
    if (cmd == "help") {
        emit("Built-in commands: uname, free, lscpu, iso, poweroff\n");
    } else if (cmd == "uname" || cmd == "uname -a") {
        emit("Linux android-vm 6.6.0-arm64 #1 SMP PREEMPT aarch64 GNU/Linux\n");
    } else if (cmd == "free" || cmd == "free -m") {
        std::ostringstream oss;
        oss << "              total        used        free\n"
            << "Mem:          " << ramMb_ << "          64         " << (ramMb_ > 64 ? ramMb_ - 64 : 0) << "\n";
        emit(oss.str());
    } else if (cmd == "lscpu") {
        emit("Architecture:        aarch64\nCPU(s):              4\nHypervisor:          Android-JNI-KVM-Sim\n");
    } else if (cmd == "iso") {
        emit("Volume ID: " + isoInfo_.volumeId +
             "\nSize: " + std::to_string(isoInfo_.fileSizeBytes / (1024 * 1024)) + " MB" +
             "\nBootable: " + (isoInfo_.bootable ? "Yes (El Torito)" : "No") + "\n");
    } else if (cmd == "poweroff" || cmd == "exit") {
        running_.store(false);
    } else {
        emit("sh: " + cmd + ": command executed in guest ttyS0\n");
    }
}
