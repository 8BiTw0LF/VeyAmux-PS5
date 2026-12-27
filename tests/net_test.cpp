// net_test ADDRESS: a request to a server here, and a file read from it. Run with tests/title_net.c in front, as a title on the console sees its sockets.
#include "../app/media/net.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
namespace vey { void logLine(const char *f, ...) { va_list a; va_start(a, f); std::vprintf(f, a); va_end(a); std::puts(""); } }
int main(int, char **v) {
    using namespace vey; net::start(""); const std::string at = v[1]; int bad = 0; const auto check = [&](bool ok, const char *w, const std::string &why = "") { std::printf("%s %s %s\n", ok ? "ok  " : "FAIL", w, why.c_str()); bad += !ok; };
    net::Request r; const std::vector<std::string> who = { "Authorization: MediaBrowser Token=\"JFKEY\"" }; r.url = at + "/Videos/1/ms/Subtitles/4/Stream.srt"; r.headers = who; r.seconds = 5; const net::Reply a = net::fetch(r); check(a.status == 200 && a.body.find("verden") != std::string::npos, "an answer, with a title's sockets", a.error);
    net::File f; std::string e; check(f.open(at + "/Videos/1/stream", who, e), "a file is opened", e); uint8_t b[4096]; check(f.read(b, 4096) > 0 && b[0] == 0x1a, "and read"); f.close();
    return bad != 0;
}
