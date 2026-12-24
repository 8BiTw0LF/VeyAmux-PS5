#!/usr/bin/env python3
"""Tiny games of our own for testing the cores: each begins, sets a colour where that takes a few bytes, and then waits for ever.
    tests/core_games.py FOLDER
"""
import struct, sys, zlib
from pathlib import Path
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
def put(name, data): (out/name).write_bytes(bytes(data))
def at(size, parts, fill=0):
    d = bytearray([fill])*size
    for o, b in parts: d[o:o+len(b)] = b
    return d
# 6502: picture on, colour 0x16 (red) everywhere; then loop
nes = bytes([0x78,0xD8,0xA2,0xFF,0x9A, 0x2C,2,0x20,0x10,0xFB, 0x2C,2,0x20,0x10,0xFB, 0xA9,0x3F,0x8D,6,0x20,0xA9,0,0x8D,6,0x20,0xA9,0x16,0x8D,7,0x20, 0xA9,0,0x8D,6,0x20,0x8D,6,0x20, 0xA9,0x1E,0x8D,1,0x20])
nes += b'\x4c' + struct.pack('<H', 0xC000+len(nes))
put('nes.nes', b'NES\x1a\x01\x01\0\0'+bytes(8)+at(16384, [(0, nes), (0x3FFA, struct.pack('<HHH', 0xC000, 0xC000, 0xC000))])+bytes(8192))
put('fds.fds', b'FDS\x1a\x01'+bytes(11)+bytes(65500))
# 65816: green backdrop
s = bytes([0x78,0x18,0xFB,0xE2,0x30,0xA9,0x8F,0x8D,0,0x21,0xA9,0,0x8D,0x21,0x21,0xA9,0xE0,0x8D,0x22,0x21,0xA9,3,0x8D,0x22,0x21,0xA9,0x0F,0x8D,0,0x21,0x80,0xFE])
rom = at(0x10000, [(0, s), (0x7FC0, b'VEYAMUX TEST         '+bytes([0x20,0,6,0,1,0,0])), (0x7FE4, struct.pack('<6H', *[0x8000]*6)), (0x7FF4, struct.pack('<6H', *[0x8000]*6))])
c = (sum(rom)+0x1FE) & 0xFFFF; rom[0x7FDC:0x7FE0] = struct.pack('<HH', c ^ 0xFFFF, c); put('snes.sfc', rom)
# 68000: blue backdrop
m = bytes.fromhex('46FC2700 33FC8004 00C00004 33FC8144 00C00004 33FC8700 00C00004 23FCC0000000 00C00004 33FC0E00 00C00000 60FE')
put('md.md', at(0x20000, [(0, struct.pack('>II', 0xFFFE00, 0x200)+struct.pack('>I', 0x200)*62), (0x100, b'SEGA MEGA DRIVE '+b'(C)VEYA 2026.DEC'+b'VEYAMUX TEST'.ljust(48)*2+b'GM 00000000-00'), (0x1A0, struct.pack('>4I', 0, 0x1FFFF, 0xFF0000, 0xFFFFFF)), (0x1F0, b'JUE'), (0x200, m)]))
# Z80
z = bytes([0xF3,0x31,0xF0,0xDF,0x3E,0x04,0xD3,0xBF,0x3E,0x80,0xD3,0xBF, 0x3E,0x00,0xD3,0xBF,0x3E,0xC0,0xD3,0xBF,0x3E,0x33,0xD3,0xBE,0x18,0xFE])
sms = at(0x8000, [(0, z), (0x7FF0, b'TMR SEGA\0\0\0\0\0\0\0\x4c')])
for n in ('sms.sms', 'gg.gg', 'sg.sg'): put(n, sms)
put('col.col', at(0x4000, [(0, b'\x55\xAA'), (10, b'\x24\x80'), (0x24, b'\x18\xFE')]))
put('msx.rom', at(0x4000, [(0, b'AB\x10\x40'), (0x10, b'\x18\xFE')]))
gb = at(0x8000, [(0x100, b'\x00\xC3\x50\x01'), (0x104, bytes.fromhex('CEED6666CC0D000B03730083000C000D0008111F8889000EDCCC6EE6DDDDD999BBBB67636E0EECCCDDDC999FBBB9333E')), (0x134, b'VEYAMUX'), (0x150, b'\x3E\xE4\xE0\x47\x18\xFE')])
x = 0
for b in gb[0x134:0x14D]: x = (x-b-1) & 0xFF
gb[0x14D] = x; put('gb.gb', gb); gb[0x143] = 0x80
x = 0
for b in gb[0x134:0x14D]: x = (x-b-1) & 0xFF
gb[0x14D] = x; put('gbc.gbc', gb)
# ARM: video mode 3, one colour
arm = struct.pack('<10I', 0xE3A00301, 0xE3A01B01, 0xE2811003, 0xE5801000, 0xE3A02406, 0xE3A0301F, 0xE3A04B4B, 0xE0C230B2, 0xE2544001, 0x1AFFFFFC)+struct.pack('<I', 0xEAFFFFFE)
g = at(0x8000, [(0, struct.pack('<I', 0xEA00002E)), (0xA0, b'VEYAMUXTESTAVEY01'), (0xB2, b'\x96'), (0xC0, arm)]); g[0xBD] = (-(sum(g[0xA0:0xBD])+0x19)) & 0xFF; put('gba.gba', g)
nds = at(0x20000, [(0, b'VEYAMUXTESTAVEYA00'), (0x20, struct.pack('<8I', 0x4000, 0x02000000, 0x02000000, 0x200, 0x8000, 0x02380000, 0x02380000, 0x200)), (0x80, struct.pack('<II', 0x20000, 0x4000)), (0x4000, struct.pack('<I', 0xEAFFFFFE)), (0x8000, struct.pack('<I', 0xEAFFFFFE))]); put('nds.nds', nds)
put('pce.pce', at(0x8000, [(0, bytes([0x78,0xD4,0xA9,0xFF,0x53,1,0x80,0xFE])), (0x1FF6, struct.pack('<5H', *[0xE000]*5))]))
put('sgx.pce', at(0x8000, [(0, bytes([0x78,0xD4,0xA9,0xFF,0x53,1,0x80,0xFE])), (0x1FF6, struct.pack('<5H', *[0xE000]*5))]))
put('a26.a26', at(4096, [(0, bytes([0x78,0xA9,0x44,0x85,9,0x85,2,0x4C,5,0xF0])), (0xFFA, struct.pack('<3H', *[0xF000]*3))]))
put('a52.a52', at(0x4000, [(0, bytes([0x4C,0,0x80])), (0x3FFC, b'\xff\0\x00\x80')]))
put('a78.a78', at(0x8000, [(0, bytes([0x78,0xD8,0xA9,0x35,0x85,0x20,0x4C,6,0x80])), (0x7FF8, b'\xff\x83'+struct.pack('<3H', *[0x8000]*3))]))
put('lynx.lnx', b'LYNX\0\2\0\0\1\0'+b'VEYAMUX'.ljust(32, b'\0')+bytes(22)+bytes(0x20000))
put('jag.j64', at(0x100000, [(0x400, struct.pack('>II', 0x04040404, 0x802000)), (0x2000, b'\x60\xFE')]))
v = at(0x80000, [(0x7FFFF0, b'')]); v = bytearray(0x80000); v[-16:-12] = struct.pack('<HH', 0x8BFF, 0x8BFF) ; put('vb.vb', v)
w = at(0x20000, [(0, b'\xEB\xFE'), (0x1FFF0, bytes([0xEA,0,0,0,0xE0,0, 0,0,1,0,0,0,0,0,0,0]))]); w[-2:] = struct.pack('<H', sum(w[:-2]) & 0xFFFF); put('ws.ws', w); w[-9] = 1; w[-2:] = struct.pack('<H', sum(w[:-2]) & 0xFFFF); put('wsc.wsc', w)
put('ngp.ngp', at(0x80000, [(0, b'COPYRIGHT BY SNK CORPORATION'), (0x1C, struct.pack('<I', 0x200040)), (0x40, b'\x68\xFE')]))
put('min.min', at(0x10000, [(0x2100, b'MN'), (0x2102, b'\xF1\x1C'), (0x21A4, b'NINTENDO'), (0x2120, b'\xF1\xFF')]))
put('vec.vec', b'g GCE 2026\x80\0\0\xF8\x50\x20\xE0VEYAMUX\x80\0'+b'\xBD\xF1\x92\x20\xFB'+bytes(100))
put('int.int', at(0x4000, []))
put('o2.bin', at(2048, [(0, b'\x04\x00')]))
put('sv.sv', at(0x10000, [(0xC000, b'\x4C\x00\xC0'), (0xFFFA, struct.pack('<3H', *[0xC000]*3))]))
# computers: an empty program or an empty disk
put('c64.prg', struct.pack('<H', 0x801)+bytes([0x0B,8,10,0,0x9E])+b'2061\0\0\0'+bytes([0xEE,0x20,0xD0,0x4C,0x0D,8]))
put('zx.sna', bytes(19)+bytes([0,0,0x3F,1,0,0x80,1,2])+at(49152, [(0, bytes(6144)+b'\x51'*768), (0x4000, b'\x18\xFE'), (0x3FFE, b'')]))
put('xex.xex', b'\xff\xff'+struct.pack('<HH', 0x2000, 0x2007)+bytes([0xA9,0x46,0x8D,0xC8,2,0x4C,5,0x20])+struct.pack('<HHH', 0x2E0, 0x2E1, 0x2000))
adf = bytearray(901120); adf[:4] = b'DOS\0'; put('amiga.adf', adf)
put('dos.com', bytes([0xB8,0x13,0,0xCD,0x10,0xB8,0,0xA0,0x8E,0xC0,0x31,0xFF,0xB9,0,0xFA,0xB0,0x28,0xF3,0xAA,0xEB,0xFE]))
put('psx.exe', b'PS-X EXE'+bytes(8)+struct.pack('<IIII', 0x80010000, 0, 0x80010000, 2048)+bytes(16)+struct.pack('<II', 0x801FFFF0, 0)+bytes(2048-56)+at(2048, [(0, struct.pack('<8I', 0x3C081F80, 0x3C090300, 0xAD091814, 0x3C0902FF, 0x352900C0, 0xAD091810, 0x1000FFFF, 0))]))
# MIPS: the picture and a list for the N64's drawing chip, orange with a blue box; then loop
def mips(writes):
    c = b''
    for a, v in writes: c += struct.pack('>5I', 0x3C080000 | a >> 16, 0x35080000 | a & 0xFFFF, 0x3C090000 | v >> 16, 0x35290000 | v & 0xFFFF, 0xAD090000)
    return c+struct.pack('>2I', 0x1000FFFF, 0)
rdp = [0x3F10013F, 0x00100000, 0x2D000000, 0x005003C0, 0x2F300000, 0, 0x37000000, 0xFC01FC01, 0x364FC3BC, 0, 0x27000000, 0, 0x37000000, 0x003F003F, 0x36320258, 0x00140118, 0x29000000, 0]
n64 = [(0xA0200000+4*i, v) for i, v in enumerate(rdp)]+[(0xA410000C, 0x15), (0xA4100000, 0x200000), (0xA4100004, 0x200000+4*len(rdp))]
n64 += [(0xA4400000+4*i, v) for i, v in enumerate([0x3302, 0x100000, 320, 2, 0, 0x03E52239, 0x20D, 0xC15, 0x0C150C15, 0x006C02EC, 0x002501FF, 0x000E0204, 0x200, 0x400])]
put('n64.z64', at(0x101000, [(0, struct.pack('>4I', 0x80371240, 15, 0x80001000, 0x144C)), (0x20, b'VEYAMUX TEST        '), (0x3B, b'NVYE'), (0x40, mips(n64))]))
# SH-4: the Dreamcast's picture on, 640x480 in 16 bits, and every pixel green, again and again
regs = [(0xA05F80E8, 0x00160000), (0xA05F8050, 0), (0xA05F8054, 0x500), (0xA05F805C, 0x00100000 | 479 << 10 | 319), (0xA05F8044, 5)]
sh = struct.pack('<16H', 0xD007, 0x6106, 0x2118, 0x8902, 0x6206, 0xAFFA, 0x2122, 0xD105, 0xD305, 0xD206, 0x2122, 0x7104, 0x4310, 0x8BFB, 0xAFF7, 0x0009)
sh += struct.pack('<4I', 0x8C010030, 0xA5000000, 640*480//2, 0x07E007E0)+b''.join(struct.pack('<II', a, v) for a, v in regs)+bytes(8)
put('dc.elf', b'\x7fELF\1\1\1'+bytes(9)+struct.pack('<HHIIIIIHHHHHH', 2, 42, 1, 0x8C010000, 52, 0x100, 0, 52, 32, 1, 40, 2, 1)+struct.pack('<8I', 1, 0x1000, 0x8C010000, 0x8C010000, len(sh), len(sh), 7, 0x1000)+bytes(0x100-84)+bytes(40)+struct.pack('<10I', 0, 3, 0, 0, 0x200, 1, 0, 0, 1, 0)+bytes(0x1000-0x150)+sh)
# MIPS: a PSP program, every pixel of its screen purple. Its module says which of the system's functions it calls
base = 0x08804000; psp = bytearray(0x200)
code = [0x3C084400, 0x3C09FFC0, 0x352900C0, 0x3C0A0002, 0x354A2000, 0xAD090000, 0x25080004, 0x254AFFFF, 0x1540FFFC, 0,
        0x24040000, 0x240501E0, 0x0C000000 | (base+0x100 >> 2), 0x24060110, 0x3C044400, 0x24050200, 0x24060003, 0x0C000000 | (base+0x108 >> 2), 0x24070001, 0x0C000000 | (base+0x110 >> 2), 0, 0x1000FFFD, 0]
psp[:4*len(code)] = struct.pack('<%dI' % len(code), *code)
psp[0x100:0x118] = struct.pack('<2I', 0x03E00008, 0)*3
psp[0x120:0x12C] = struct.pack('<3I', 0x0E20F177, 0x289D82FE, 0x984C27E7); psp[0x130:0x13B] = b'sceDisplay\0'
psp[0x140:0x154] = struct.pack('<IHHBBHII', base+0x130, 0, 0x4001, 5, 0, 3, base+0x120, base+0x100)
psp[0x160:0x194] = struct.pack('<HBB28s5I', 0, 1, 1, b'VeyAmuxTest', base+0x4000, base+0x158, base+0x158, base+0x140, base+0x154)
put('psp.elf', b'\x7fELF\1\1\1'+bytes(9)+struct.pack('<HHIIIIIHHHHHH', 2, 8, 1, base, 52, 0, 0x10A23001, 52, 32, 1, 40, 0, 0)+struct.pack('<8I', 1, 0x100, base, 0x100+0x160, len(psp), len(psp), 7, 16)+bytes(0x100-84)+bytes(psp))
put('none.bin', bytes(2352*600)); put('none.cue', b'FILE "none.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n')
print(len(list(out.iterdir())), 'games')
