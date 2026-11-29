#!/usr/bin/env python3
"""Makes the Vita bubble icon and LiveArea pictures (8-bit indexed PNGs, as the Vita wants them).
Plain Python, no libraries needed.  Usage: make_icons.py <output sce_sys folder>"""
import os, struct, sys, zlib

PAL = [(0x0E, 0x16, 0x20), (0x1B, 0x3A, 0x6B), (0xF2, 0xC2, 0x1B), (0x15, 0x15, 0x15), (0xFF, 0xFF, 0xFF),
       (0x4F, 0xA2, 0xFF), (0xA9, 0xC4, 0xD8), (0x46, 0x49, 0x4E), (0x6E, 0x9A, 0x4E)]
NAVY, BLUE, YELLOW, BLACK, WHITE, LIGHT, SKY, ROAD, GRASS = range(9)

FONT = {  # 5x7, one string per row
    'A': ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    'D': ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    'E': ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    'G': ["01110", "10001", "10000", "10111", "10001", "10001", "01111"],
    'H': ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    'I': ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
    'L': ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    'N': ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    'O': ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    'P': ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    'R': ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    'S': ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    'T': ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    '3': ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    ' ': ["00000"] * 7,
}

def canvas(w, h, c):
    return [[c] * w for _ in range(h)]

def rect(img, x, y, w, h, c):
    for j in range(max(0, y), min(len(img), y + h)):
        row = img[j]
        for i in range(max(0, x), min(len(row), x + w)):
            row[i] = c

def text(img, x, y, s, px, c):
    for ch in s:
        g = FONT[ch]
        for r in range(7):
            for k in range(5):
                if g[r][k] == '1':
                    rect(img, x + k * px, y + r * px, px, px, c)
        x += 6 * px

def text_w(s, px):
    return len(s) * 6 * px - px

def checker(img, x, y, w, h, sq):
    for j in range(0, h, sq):
        for i in range(0, w, sq):
            rect(img, x + i, y + j, min(sq, w - i), min(sq, h - j), YELLOW if ((i // sq + j // sq) % 2 == 0) else BLACK)

def write_png(path, img):
    h, w = len(img), len(img[0])
    raw = b''.join(b'\x00' + bytes(row) for row in img)
    def chunk(t, d):
        c = t + d
        return struct.pack('>I', len(d)) + c + struct.pack('>I', zlib.crc32(c) & 0xFFFFFFFF)
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 3, 0, 0, 0))
    data += chunk(b'PLTE', b''.join(bytes(p) for p in PAL))
    data += chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)

def icon():
    img = canvas(128, 128, NAVY)
    rect(img, 0, 0, 128, 18, BLUE)
    rect(img, 30, 4, 30, 10, LIGHT)
    rect(img, 68, 4, 30, 10, BLUE)
    checker(img, 0, 92, 128, 20, 10)
    text(img, (128 - text_w('LASH', 5)) // 2, 26, 'LASH', 5, WHITE)
    text(img, (128 - text_w('3D', 4)) // 2, 62, '3D', 4, YELLOW)
    return img

def bg():
    img = canvas(840, 500, SKY)
    rect(img, 0, 330, 840, 170, GRASS)
    rect(img, 0, 380, 840, 70, ROAD)
    for x in range(0, 840, 80):
        rect(img, x, 412, 40, 6, WHITE)
    rect(img, 470, 150, 300, 180, WHITE)          # the station
    rect(img, 470, 200, 300, 22, BLUE)
    text(img, 520, 160, 'POLITI', 6, BLUE)
    for i in range(6):
        rect(img, 490 + i * 46, 240, 26, 30, NAVY)
    rect(img, 80, 330, 260, 60, WHITE)            # patrol car
    rect(img, 130, 290, 160, 44, WHITE)
    rect(img, 145, 298, 60, 30, NAVY); rect(img, 215, 298, 60, 30, NAVY)
    checker(img, 80, 350, 260, 20, 10)
    rect(img, 150, 280, 50, 10, LIGHT); rect(img, 220, 280, 50, 10, BLUE)
    rect(img, 100, 382, 40, 22, BLACK); rect(img, 280, 382, 40, 22, BLACK)
    text(img, 40, 40, 'LIGHTS AND SIRENS', 5, NAVY)
    text(img, 40, 90, 'HALDEN 3D', 5, BLUE)
    return img

def startup():
    img = canvas(280, 158, NAVY)
    checker(img, 0, 128, 280, 30, 15)
    text(img, (280 - text_w('LASH 3D', 6)) // 2, 30, 'LASH 3D', 6, WHITE)
    text(img, (280 - text_w('POLITI', 4)) // 2, 90, 'POLITI', 4, YELLOW)
    return img

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'sce_sys'
    write_png(os.path.join(out, 'icon0.png'), icon())
    write_png(os.path.join(out, 'livearea', 'contents', 'bg.png'), bg())
    write_png(os.path.join(out, 'livearea', 'contents', 'startup.png'), startup())
    with open(os.path.join(out, 'livearea', 'contents', 'template.xml'), 'w') as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n'
                '<livearea style="a1" format-ver="01.00" content-rev="1">\n'
                '  <livearea-background>\n    <image>bg.png</image>\n  </livearea-background>\n'
                '  <gate>\n    <startup-image>startup.png</startup-image>\n  </gate>\n</livearea>\n')
    print('icons written to', out)
