// One rectangle of the interface (app/ui.h's Quad). Measures are in units of a 1920 x 1080 screen.
struct Quad { vec4 rect; vec4 uv; vec4 c0; vec4 c1; vec4 p; };   // p: radius, border or outline width, softness, kind
