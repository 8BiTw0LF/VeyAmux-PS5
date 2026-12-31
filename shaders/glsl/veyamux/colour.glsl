// Ordinary colour and HDR in one: 1.0 is the white of everything ordinary, what is brighter goes above it, and colours BT.709 has not go below 0.
// Coded with the curve of ordinary pictures (2.2), so that layers are mixed as they always were.
vec3 fromPq(vec3 e) { e = pow(max(e, 0.), vec3(1. / 78.84375)); return pow(max(e - .8359375, 0.) / (18.8515625 - 18.6875 * e), vec3(1. / .1593017578125)) * 10000.; }      // to nits
vec3 toPq(vec3 l) { l = pow(clamp(l / 10000., 0., 1.), vec3(.1593017578125)); return pow((.8359375 + 18.8515625 * l) / (1. + 18.6875 * l), vec3(78.84375)); }
vec3 narrow(vec3 l) { return vec3(dot(l, vec3(1.660491, -.587641, -.072850)), dot(l, vec3(-.124550, 1.132900, -.008349)), dot(l, vec3(-.018151, -.100579, 1.118730))); }          // BT.2020 to BT.709
vec3 widen(vec3 l) { return vec3(dot(l, vec3(.627404, .329283, .043313)), dot(l, vec3(.069097, .919540, .011362)), dot(l, vec3(.016391, .088013, .895595))); }                  // and back
vec3 curve(vec3 l) { return sign(l) * pow(abs(l), vec3(1. / 2.2)); }
vec3 straight(vec3 c) { return sign(c) * pow(abs(c), vec3(2.2)); }
