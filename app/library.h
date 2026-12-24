// VeyAmux for PS5 - the retro games: the systems, the folders people put their files in, and which cores there are.
//
// Everything lies in folders named "veyamux": /data/veyamux on the console (what FTP reaches), /mnt/usb0/veyamux and so on on
// a drive, and the title's own folder for the cores that come with VeyAmux. In each: games/<system>, bios, cores.
// Saves, states and settings are always on the first of them that can be written.
#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace vey {

struct System {
    const char *id, *name, *folders;                   // its folder's name first, then other names people use
    const char *files;                                 // the games' file types ("nes|fds"); "" = whatever the core reads
    const char *cores;                                 // the cores that play it, the best first
    const char *bios;                                  // files it cannot do without, any of them ("a.bin|b.bin"); "" = none
    const char *optional;                              // files that make it better
    bool disc = false;
};
const std::vector<System> &systems();

struct RetroFile { std::string name, path, picture; };
struct RetroSystem {
    std::string id, name, folder;                      // folder: where its games go
    std::string bios, optional;
    bool biosFound = true;
    std::vector<std::string> cores;                    // files, the best first; empty = none is installed
    std::vector<std::string> wantedCores;              // their names, when there is none
    std::vector<RetroFile> games;
};
struct RetroCoreFile { std::string name, path; bool own = false; };   // own: put there by the person

class Library {
public:
    ~Library();
    void scan();                                       // on a thread of its own
    bool ready() const { return ready_; }
    bool looking() const { return looking_; }
    std::vector<RetroSystem> list();                   // those with games first
    std::vector<RetroCoreFile> cores();
    std::string home() { std::lock_guard l(m_); return home_; }              // the folder people should use
    static std::string pickHome(const std::string &titleRoot, const std::string &wanted = "/data/veyamux");   // the first that can be written
    std::string titleRoot = "/app0";
    std::vector<std::string> roots;                    // where to look; filled by scan() when empty

private:
    void run();
    std::thread thread_;
    std::atomic<bool> ready_{ false }, looking_{ false };
    std::mutex m_;
    std::vector<RetroSystem> systems_;
    std::vector<RetroCoreFile> cores_;
    std::string home_;
};

}  // namespace vey
