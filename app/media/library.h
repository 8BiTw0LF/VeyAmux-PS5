// Films and series from Jellyfin and Plex servers, as in VeyAmux for Linux (src/MediaLibrary.cpp): the same questions to the servers, so what is
// seen, how far, and what comes next is the same everywhere. All work is done on threads of its own; a page asks for a View of it.
//   Jellyfin: found on the home network, signed in with Quick Connect (a code that is confirmed in another Jellyfin app)
//   Plex:     signed in with a code at plex.tv/link; every server of the account is added
//   Files:    films of one's own, on the console or a USB drive (files.h)
// Access keys lie in one file that only VeyAmux reads, go in headers only, and are never logged.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "files.h"
#include "net.h"
#include "../strings.h"

namespace vey {

struct MediaItem {
    enum Kind { Folder, Video, AddServer, SignOut };
    Kind kind = Folder; const Text *name = nullptr;    // name: a text of VeyAmux's own, instead of the title
    std::string key, title, sub, level, extra, overview, picture, pictureFile;     // picture: its address on the server; pictureFile: where it lies here
    std::string rating, part, series, season;
    std::string cover, coverFile;                       // an episode's: its series' poster, as picture and pictureFile
    bool wide = false, played = false, episode = false;
    double resume = 0, duration = 0;
    std::string label(int language) const { return name ? name->in[language] : title; }
};
struct MediaPart { bool intro; double from, to; };     // the intro, or the credits
struct MediaSource { std::string url, title; std::vector<std::string> headers; double start = 0; };

class MediaLibrary {
public:
    enum class Kind { Jellyfin, Plex, Files };
    struct View {
        bool busy = false, signIn = false;             // signIn: there is no server yet, or another one is being added
        std::vector<std::string> path;                 // the titles down to where it is; the first is the server's name
        std::vector<MediaItem> items;
        std::vector<net::Found> found; bool searching = false;   // Jellyfin servers on the network
        std::string code, address;                     // the code to confirm, and where
        const Text *message = nullptr;
        int number = 0;                                // counts up when the items are other ones
    };
    ~MediaLibrary();
    void open(Kind kind, const std::string &folder);   // folder: where the servers' file and the pictures are kept
    View view();
    void enter(int item);                              // a folder; or one of the two at the end
    bool back();                                       // one level up; false at the top
    void again();
    void find(const std::string &text);                // in all of the server; a new search takes the place of the last
    void search();                                     // for Jellyfin servers
    void signIn(const std::string &address);           // Jellyfin (an address); Plex takes none
    void want(int item);                               // its picture is on the screen

    // playing: the library hears how far it is, and tells the server
    bool play(const MediaItem &item, bool fromStart, MediaSource &out);
    void progress(double at, double duration, bool paused, bool ended = false);      // about every frame; it tells the server every 10 s
    void stop();                                       // (and with the last position)
    std::vector<MediaPart> parts();
    bool next(MediaItem &out);                         // the episode after it
    std::vector<std::pair<std::string, std::string>> takeSubtitles();                // files beside the film: a name, and the text

    static std::string address(std::string typed);     // "10.0.0.5" -> "http://10.0.0.5:8096"

private:
    struct Server { std::string id, kind, name, url, user, token; std::vector<std::string> uris; };
    struct Level { std::string title, kind, id, extra; const Text *name = nullptr; };
    void work(int which);
    void push(int which, std::function<void()> job);
    void load(); void save();
    void list(); void listing(Server s, Level l, int number);
    void done(std::vector<MediaItem> items, int number, const Text *message = nullptr);
    void askSignIn(); void say(const Text *t);
    void quickConnect(std::string url, int number); void plexCode(int number);
    void signedIn(const std::string &url, const std::string &name, const std::string &answer);
    void pictures();
    std::vector<std::string> headers(const Server &s) const;
    net::Reply get(const Server &s, const std::string &path, int seconds = 20, bool always = false);     // always: also when VeyAmux is closing
    net::Reply post(const Server &s, const std::string &path, const std::string &json);
    std::string base(const Server &s);                 // the address that answers ("": none)
    void files(const Level &l, int number);
    void extras(Server s, MediaItem it, int film);
    void report(Server s, MediaItem it, double at, double duration, bool paused, int state);     // state: 0 start, 1 on the way, 2 stopped, 3 seen

    Kind kind_ = Kind::Jellyfin; std::string folder_, device_;
    std::mutex m_; std::condition_variable cv_; std::thread threads_[3]; std::deque<std::function<void()>> jobs_[3];     // 0 lists, 1 pictures, 2 what plays
    std::atomic<bool> quit_{ false };
    std::vector<Server> servers_; int current_ = -1;
    std::vector<Level> levels_; View view_; std::atomic<int> number_{ 0 }, signNumber_{ 0 };
    std::map<std::string, std::string> answering_;     // a Plex server's address that answered
    std::deque<int> wanted_; std::set<std::string> fetched_;
    // what plays
    FilmFiles own_; int film_ = 0; Server from_; MediaItem now_, next_; bool hasNext_ = false, playing_ = false;
    std::vector<MediaPart> parts_; std::vector<std::pair<std::string, std::string>> subtitles_;
    double at_ = 0, length_ = 0, told_ = 0; bool paused_ = false;
};

}  // namespace vey
