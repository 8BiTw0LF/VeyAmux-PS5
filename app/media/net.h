// HTTP and HTTPS for VeyAmux itself. Certificates are always checked. Access keys go in headers, never in an address, and nothing here is
// logged but the server's name and what went wrong.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct sockaddr_in;

namespace vey::net {

void start(const std::string &certificates);           // once, before anything else (the file with the certificates to trust)

// Kept open between requests to the same server, or with the cookies that belong together. One thread at a time.
class Line { public: Line() = default; ~Line(); Line(const Line &) = delete; Line &operator=(const Line &) = delete; void *curl = nullptr; bool cookies = false; };
struct Request { std::string url; std::vector<std::string> headers; std::string body; bool post = false, gone = false; int seconds = 20; const std::atomic<bool> *stop = nullptr; Line *line = nullptr;
                 std::string certificate, key, only; };           // gone: DELETE. For a PC at home: who asks (PEM), and the one key it may answer with ("sha256//..."), instead of the known certificates
struct Reply { int status = 0; std::string body, error; bool ok() const { return status == 200 || status == 201 || status == 204; } };   // status 0: no answer
Reply fetch(const Request &r);
std::string escape(const std::string &text);
std::string hostOf(const std::string &url);
std::string serverOf(const std::string &url);          // "https://name:port"

void dontWait(int socket);                            // calls on it come back at once
bool address(const std::string &host, int port, sockaddr_in &out);     // a name or an address
std::string here();                                    // this console's address at home ("": unknown)

// A line that stays open and is spoken on from both ends (the chat). One thread at a time.
class Talk {
public:
    Talk() = default; ~Talk() { close(); } Talk(const Talk &) = delete; Talk &operator=(const Talk &) = delete;
    bool open(const std::string &server, const std::atomic<bool> *stop);      // "https://name:port": with TLS, "http://": without
    bool say(const std::string &text);
    int hear(std::string &out);                        // how much came; 0: nothing right now; -1: it is gone
    void close();

private:
    void *call_ = nullptr;
};

struct Found { std::string name, url; };
std::vector<Found> findJellyfin(double seconds);       // the servers on the home network that answer

// A file on a server, read as if it lay here: it is fetched ahead of what is read, and goes on by itself after a broken connection.
class File {
public:
    ~File() { close(); }
    bool open(const std::string &url, const std::vector<std::string> &headers, std::string &error, int64_t piece = 0, size_t room = size_t(64) << 20);      // piece: asked for at most so much at a time (some servers are slow or refuse else), less to begin with; room: how much of it is held here
    void stop();                                       // whoever waits in read() gets -1; from any thread
    void close();
    int read(uint8_t *to, int count);                  // 0: the end; -1: stopped, or it cannot be had
    bool seek(int64_t at);
    int64_t size() const { return size_; }
    int64_t position() const { return at_; }
    bool canSeek() const { return ranges_; }
    bool refused() const { return refused_; }

private:
    size_t room_ = 0;                                  // an eighth of it is for what was read already
    static size_t arrived(char *data, size_t one, size_t count, void *self);
    static size_t header(char *data, size_t one, size_t count, void *self);
    void run();
    std::string url_; std::vector<std::string> headers_;
    std::vector<uint8_t> ring_;
    std::mutex m_; std::condition_variable cv_; std::thread thread_;
    int64_t piece_ = 0, now_ = 0, size_ = -1, tail_ = 0, head_ = 0, from_ = 0;       // tail_..head_ of the file is in the ring; from_: where this connection began
    std::atomic<int64_t> at_{ 0 };
    std::atomic<bool> stop_{ false }, refused_{ false };
    bool ranges_ = false, answered_ = false, restart_ = false, done_ = false, failed_ = false;
    int status_ = 0; std::string error_;
};

}  // namespace vey::net
