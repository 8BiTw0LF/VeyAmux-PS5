// The screen in HDR: the console shows the title's pictures as 10 bits of BT.2020 with the PQ curve (HDR10) instead of 8 bits of ordinary colour.
#pragma once

namespace vey {

class Screen {
public:
    // From the next picture shown on, all of them are HDR (or not). Nothing may be drawn or on its way when it is called. false: the console said no, and nothing changed
    static bool hdr(bool on);
    // what goes out to the television now: 0 not known, 1 ordinary, 2 HDR
    static int range();
    // the console does not take HDR from this title: it was not added as one that has it (param.json, 0x20000000 in "attribute"; EVO Player found that out)
    static bool closed();
};

}  // namespace vey
