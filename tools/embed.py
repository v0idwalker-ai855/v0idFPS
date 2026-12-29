#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import lang
o = open(sys.argv[1], 'w'); o.write('#include "main.h"\n')
for a in sys.argv[2:]:
    n, p = a.split('='); b = open(p, 'rb').read()
    if p.endswith('.html'): b = lang.page(b.decode()).encode()
    o.write('const uint8_t %s[] = {%s};\nconst size_t %s_len = %d;\n' % (n, ','.join(map(str, b)), n, len(b)))
open(os.path.dirname(sys.argv[1]) + '/notices.c', 'w', encoding='utf-8').write(lang.c())
