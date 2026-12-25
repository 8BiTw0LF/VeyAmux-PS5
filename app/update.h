// VeyAmux for PS5 - updating from inside VeyAmux: its installer (VeyAmux-Installer.elf, in the title's folder) is handed to the
// console's ELF loader and followed over 127.0.0.1 (installer/progress.h). The network is only used when people ask for this.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace vey {

class Updater {
public:
    struct State { int stage = -1, percent = 0, reason = 0; std::string version; };   // installer/progress.h; -1: not asked for
    ~Updater();
    std::string installer;                             // its file
    void start(bool tests);                            // tests: test versions too
    State state();
    bool busy();                                       // it is under way: do not leave the page

private:
    void run(bool tests);
    bool ask(bool tests, State &out);
    std::mutex m_;
    State state_;
    std::thread thread_;
    std::atomic<bool> quit_{ false }, running_{ false };
};

}  // namespace vey
