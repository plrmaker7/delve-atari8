#!/usr/bin/env python3
"""Packages the Atari version for itch.io:

  delve-atari8.zip   delve.atr (with an empty save sector), delve.xex, README.txt,
                     LICENSE-OGL.txt
  itch/*.html        the page section and devlog posts, from itch/*.md, to paste into itch.io

usage: mkitch.py <delve.atr> <delve.xex> <out.zip>
"""
import html, re, sys, zipfile

atr_p, xex_p, out = sys.argv[1:4]

atr = bytearray(open(atr_p, 'rb').read())
SAVE = 16 + (511 - 1) * 128           # ATR header + sector 511: the saved hero
atr[SAVE:SAVE + 128] = bytes(128)     # ship without whoever was saved while testing

with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    def add(name, data):
        info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        z.writestr(info, data)
    add('delve.atr', bytes(atr))
    add('delve.xex', open(xex_p, 'rb').read())
    add('README.txt', open('itch/README.txt', 'rb').read().replace(b'\n', b'\r\n'))
    add('LICENSE-OGL.txt', open('../LICENSE-OGL.txt', 'rb').read())


def inline(s):
    s = html.escape(s, quote=False)
    s = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', s)
    return re.sub(r'\*(.+?)\*', r'<em>\1</em>', s)


def md_to_html(md, title):
    out, para, in_list = [], [], False
    def flush():
        if para:
            out.append('<p>%s</p>' % inline(' '.join(para)))
            para.clear()
    for line in md.split('\n'):
        if line.startswith('- '):
            flush()
            if not in_list:
                out.append('<ul>'); in_list = True
            out.append('<li>%s</li>' % inline(line[2:]))
            continue
        if in_list:
            out.append('</ul>'); in_list = False
        m = re.match(r'(#+) (.*)', line)
        if m:
            flush()
            n = len(m.group(1))
            out.append('<h%d>%s</h%d>' % (n, inline(m.group(2)), n))
        elif not line.strip():
            flush()
        else:
            para.append(line.strip())
    flush()
    if in_list:
        out.append('</ul>')
    return ('<!doctype html><html lang="en"><head><meta charset="utf-8">\n'
            '<meta name="viewport" content="width=device-width, initial-scale=1"><title>%s</title>\n'
            '<style>body{font:16px/1.5 system-ui,sans-serif;max-width:720px;margin:24px auto;padding:0 16px;'
            'background:#fff;color:#222}</style></head><body>\n<div id="page">\n%s\n</div></body></html>\n'
            % (title, '\n'.join(out)))


for name, title in (('itch-atari', 'Delve Atari page section'), ('devlog-atari', 'Delve Atari devlog'),
                    ('devlog-atari-2', 'Delve Atari devlog: one screen')):
    open('itch/%s.html' % name, 'w').write(md_to_html(open('itch/%s.md' % name).read(), title))
print('%s: %s' % (out, ', '.join(z.filename for z in zipfile.ZipFile(out).infolist())))
