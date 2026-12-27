#include "recent.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>

#include <sys/stat.h>
#include <unistd.h>

#include "services.h"

namespace vey {

namespace {
constexpr size_t kKept = 40;
constexpr const char *kNames[Played::Kinds] = { "console", "retro", "pc", "xbox", "gfn" };
std::string plain(std::string s) { for (char &c : s) if (uint8_t(c) < 32) c = ' '; return s; }
void sort(std::vector<Played> &all) { std::stable_sort(all.begin(), all.end(), [](const Played &a, const Played &b) { return a.when > b.when; }); }
}  // namespace

std::vector<Played> Recent::read(const std::string &text) {
    std::vector<Played> out;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size()); std::vector<std::string> f(1);
        for (size_t i = at; i < end; ++i) if (text[i] == '\t') f.emplace_back(); else f.back() += text[i];
        at = end + 1; if (f.size() != 6 || f[2].empty()) continue;
        const auto k = std::find(std::begin(kNames), std::end(kNames), f[0]); if (k == std::end(kNames)) continue;
        out.push_back({ Played::Kind(k - std::begin(kNames)), f[2], f[3], f[4], f[5], std::strtoll(f[1].c_str(), nullptr, 10) });
    }
    return out;
}
std::string Recent::write(const std::vector<Played> &all) {
    std::string out; for (const Played &p : all) { out += kNames[p.kind]; for (const std::string &s : { std::to_string(p.when), p.id, p.place, p.name, p.picture }) out += '\t' + plain(s); out += '\n'; }
    return out;
}

void Recent::open(const std::string &file) {
    file_ = file; std::ifstream f(file, std::ios::binary); all_ = read({ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }); sort(all_);
}
void Recent::add(Played p) {
    if (p.id.empty()) return;
    p.name = plain(p.name);
    if (!p.when) p.when = int64_t(std::time(nullptr));
    all_.erase(std::remove(all_.begin(), all_.end(), p), all_.end()); all_.push_back(std::move(p)); sort(all_); if (all_.size() > kKept) all_.resize(kKept);
    if (file_.empty()) return;
    const std::string part = file_ + ".new"; { std::ofstream f(part, std::ios::binary); f << write(all_); if (!f.flush()) return; }
    chmod(part.c_str(), 0666); std::rename(part.c_str(), file_.c_str());
}

std::vector<Played> Recent::newest(const std::vector<Game> &installed, bool known) const {
    std::vector<Played> out;
    for (Played p : all_) {
        if (p.kind == Played::Console && known) {
            const auto g = std::find_if(installed.begin(), installed.end(), [&](const Game &x) { return x.id == p.id; }); if (g == installed.end()) continue;
            p.name = g->name; p.when = std::max(p.when, g->played);
        }
        if (p.kind == Played::Retro && access(p.id.c_str(), R_OK) != 0) continue;          // (its drive is not here)
        out.push_back(std::move(p));
    }
    for (const Game &g : installed) if (g.played > 0 && !isService(g)) { const Played p{ Played::Console, g.id, "", g.name, "", g.played }; if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p); }
    sort(out); if (out.size() > kShown) out.resize(kShown);
    return out;
}

}  // namespace vey
