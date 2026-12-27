// What a film is read from: bytes, one after the other. Most are files on a server; YouTube's come in pieces, and a broadcast never ends.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "net.h"

namespace vey {

class Stream {
public:
    virtual ~Stream() = default;
    virtual bool begin(double at, std::string &error) = 0;     // from its first byte; a timed one: its head, and then what lies at `at` seconds
    virtual int read(uint8_t *to, int count) = 0;              // 0: the end; -1: stopped, or it cannot be had
    virtual bool seek(int64_t) { return false; }
    virtual int64_t size() const { return -1; }
    virtual int64_t position() const { return 0; }
    virtual bool canSeek() const { return false; }
    virtual bool timed() const { return false; }               // goes to a time by begin(), and is then read as a new file
    virtual double stamp() const { return -1; }                // when what it began with is played, if it says so beside the file
    virtual double lies() const { return -1; }                 // a timed one: where in the film it begins now, when its own times say something else
    virtual bool refused() const { return false; }             // the server said no (and was not merely out of reach)
    virtual void stop() = 0;                                   // from any thread: whoever waits in read() comes back
    virtual void close() = 0;
};

class WebFile : public Stream {
public:
    WebFile(std::string url, std::vector<std::string> headers, int64_t piece = 0, size_t room = size_t(64) << 20) : url_(std::move(url)), headers_(std::move(headers)), piece_(piece), room_(room) {}
    bool begin(double, std::string &error) override { return file_.open(url_, headers_, error, piece_, room_); }
    int read(uint8_t *to, int count) override { return file_.read(to, count); }
    bool seek(int64_t at) override { return file_.seek(at); }
    int64_t size() const override { return file_.size(); }
    int64_t position() const override { return file_.position(); }
    bool canSeek() const override { return file_.canSeek(); }
    bool refused() const override { return file_.refused(); }
    void stop() override { file_.stop(); }
    void close() override { file_.close(); }

private:
    std::string url_; std::vector<std::string> headers_; int64_t piece_; size_t room_; net::File file_;
};

struct Reel { std::shared_ptr<Stream> picture, sound; double start = 0, duration = 0; };      // sound: when it does not lie in the same file; duration: when the file does not say

}  // namespace vey
