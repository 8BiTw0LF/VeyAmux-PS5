// Going back in a retro game (app/rewind.h), and buttons of one's own (app/buttons.h).
#include <cstdio>
#include <random>
#include "../app/buttons.h"
#include "../app/rewind.h"
static int bad; static void check(bool ok, const char *what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main() {
    using vey::Rewind; std::mt19937 dice(3);
    { Rewind r; std::vector<std::vector<uint8_t>> all; std::vector<uint8_t> s(130003); for (uint8_t &b : s) b = uint8_t(dice());
      for (int i = 0; i < 900; ++i) { for (int k = 0; k < 40; ++k) s[dice() % s.size()] = uint8_t(dice()); if (i % 100 == 7) for (size_t k = 0; k < s.size(); ++k) s[k] = uint8_t(dice()); if (i % 50 == 3) all.push_back(s), r.keep(s); all.push_back(s); r.keep(s); }
      check(r.steps() == all.size() - 1 && r.held() < all.size() * 130003 / 20, "a minute of states takes little room");
      bool same = true; std::vector<uint8_t> o; for (size_t i = all.size(); i-- > 0;) same &= r.back(o) && o == all[i]; check(same && !r.steps() && !r.held(), "each is the one it was, to the last"); check(r.back(o) && o == all[0], "and at the beginning it stays");
      r.keep(all[5]); r.keep(all[6]); check(r.back(o) && o == all[6] && r.back(o) && o == all[5] && r.back(o) && o == all[0], "from there it goes on"); }
    { Rewind r; std::vector<uint8_t> s(Rewind::kState), o; for (int i = 0; i < 80; ++i) { for (size_t k = 0; k < s.size(); k += 8) s[k] = uint8_t(dice()); r.keep(s); } check(r.held() <= Rewind::kRoom && r.steps() > 20 && r.back(o) && o == s, "large ones: the oldest go");
      s.resize(1000); r.keep(s); check(!r.steps() && r.back(o) && o == s, "another size begins anew"); s.resize(Rewind::kState + 1); r.keep(s); check(!r.any() && !r.back(o), "what is too large is not kept"); }
    using namespace vey::buttons; Map m = usual(); check(good(m) && through(m, 0xabcd) == 0xabcd, "the usual buttons"); give(m, 8, 0); check(good(m) && through(m, 1) == 1u << 8 && through(m, 1u << 8) == 1 && through(m, 0xf0) == 0xf0, "two that change places");
    give(m, 8, 10); give(m, 10, 13); check(good(m), "after any number of changes each has one"); m[2] = 3; m[3] = 2; check(!good(m), "Select and Start stay"); m = usual(); m[0] = 1; check(!good(m), "a broken file is not taken");
    return bad != 0;
}
