#!/usr/bin/env python3
"""The start-up code of the SDK ends a payload without a word on system software
it does not know. Checks that the finished file knows all we claim."""
import re, subprocess, sys
d = subprocess.run([sys.argv[2], '-d', sys.argv[1]], capture_output=True, text=True).stdout
want = ['14000000', '14100000', '14200000', '14220000', '14230000', '14400000', '14420000']
miss = [w for w in want if not re.search(r'cmp\w*\s+\$0x%s\b' % w, d)]
print('system software known by the start-up code:', 'all of 14.00-14.42' if not miss else 'MISSING ' + ' '.join(miss)); sys.exit(bool(miss))
