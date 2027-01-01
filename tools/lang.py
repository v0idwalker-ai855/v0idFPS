#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""src/lang.txt -> the texts of the page (JSON) and those of the notices (C)."""
import json, os
here = os.path.dirname(os.path.abspath(__file__)) + '/../src/'
def load():
    l = [x for x in open(here + 'lang.txt', encoding='utf-8').read().split('\n') if x and x[0] != '#']
    keys = l[0].split()[1:]; n = len(keys) + 1; out = {}
    assert (len(l) - 1) % n == 0, (len(l) - 1, n)
    for i in range(1, len(l), n):
        code, name = l[i].split('|'); t = dict(zip(keys, l[i + 1:i + n]), name=name); out[code] = t
        assert all(k and '|' not in k and '"' not in k and '%' not in k for k in t.values()), code
        assert 'v0idwalker-ai855' in t['by'] and 'v0idFPS' in t['fast'] and 'v0idFPS' in t['lost'] and '120' in t['hz'] and ('Unity' in t['smnote']), code
    return out
def page(html): return html.replace('/*LANG*/', json.dumps(load(), ensure_ascii=False, separators=(',', ':')).replace('</', '<\\/'))
def c():
    q = lambda s: json.dumps(s, ensure_ascii=False)
    return '#include "lang.h"\nconst notice_t notices[] = {\n' + ''.join('  {%s},\n' % ', '.join(q(x) for x in (k, t['s_lift'], t['fast'], t['mv'], t['go'], t['r_bad'], t['inst'], t['upd'], t['hot'], t['fgoff'], t['boot'], t['hzshut'], t['loaded'])) for k, t in load().items()) + '};\nconst int nnotices = sizeof(notices) / sizeof(*notices);\n'
if __name__ == '__main__': print(len(load()), 'languages:', *load())
