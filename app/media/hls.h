// A broadcast or a film in HLS: a list of short files that are read one after the other as if they were one.
#pragma once
#include <atomic>
#include <string>
#include <vector>

#include "stream.h"

namespace vey {

class Hls : public Stream {
public:
    struct Choice { std::string url, sound; int height = 0, rate = 0, bits = 0; };     // sound: a list of its own ("": in the same files)
    // what a first list offers; the best up to `height` lines comes first. A list without choices gives itself
    static std::vector<Choice> choices(const std::string &list, const std::string &url, int height);
    static std::string beside(const std::string &base, const std::string &name);       // an address that is written relative to another

    Hls(std::string url, std::vector<std::string> headers, bool film = false) : url_(std::move(url)), headers_(std::move(headers)), film_(film) {}      // film: it can be gone through, a broadcast plays on
    bool begin(double at, std::string &error) override;
    int read(uint8_t *to, int count) override;
    int64_t position() const override { return done_; }
    bool timed() const override { return film_; }
    double lies() const override { return lies_; }
    bool refused() const override { return refused_; }
    double stamp() const override { return stamp_; }
    void stop() override { stop_ = true; }
    void close() override { body_.clear(); }

protected:
    virtual void weed(std::string &) {}                 // what is not wanted in the list is taken out here

private:
    struct Part { int64_t number; std::string url; double from, length; bool cut; };
    bool list(std::string &error); bool fill(); net::Reply get(const std::string &url); void unwrap();
    std::string url_; std::vector<std::string> headers_; net::Line line_; std::atomic<bool> stop_{ false }, refused_{ false };
    std::vector<Part> parts_; bool whole_ = false; double target_ = 5; int64_t next_ = 0, done_ = 0; std::string body_, head_, headUrl_; size_t at_ = 0; double stamp_ = -1, lies_ = -1; bool film_ = false;
};

}  // namespace vey
