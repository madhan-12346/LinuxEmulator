#pragma once

#include "iso9660.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

class EmulatorCore {
public:
    using OutputCallback = std::function<void(const std::string&)>;

    EmulatorCore() = default;
    ~EmulatorCore();

    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    IsoBootInfo loadIso(const std::string& isoPath);
    bool start(uint32_t ramMb, OutputCallback onOutput);
    void stop();
    void sendInput(const std::string& input);
    bool isRunning() const { return running_.load(); }

private:
    void runLoop();
    void emit(const std::string& text);
    void handleCommand(const std::string& cmd);

    std::string isoPath_;
    IsoBootInfo isoInfo_;
    uint32_t ramMb_ = 512;
    std::vector<uint8_t> guestRam_;

    std::atomic<bool> running_{false};
    std::thread vmThread_;

    std::mutex ioMutex_;
    std::condition_variable ioCv_;
    std::queue<std::string> rxQueue_;
    OutputCallback outputCallback_;
};
