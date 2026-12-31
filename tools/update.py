#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""v0idFPS_v<version>.elf -> update/, which the update button of the app reads from the main branch."""
import glob, hashlib, json, os, re, shutil, sys
f = sys.argv[1]; b = open(f, 'rb').read(); ver = re.fullmatch(r'v0idFPS_v(\d+\.\d+(?:\.\d+)?)\.elf', os.path.basename(f))[1]
os.makedirs('update', exist_ok=True)
for old in glob.glob('update/*.elf'): os.remove(old)
shutil.copyfile(f, 'update/' + os.path.basename(f))
json.dump({'version': ver, 'file': os.path.basename(f), 'size': len(b), 'sha256': hashlib.sha256(b).hexdigest()}, open('update/latest.json', 'w'), indent=1)
print('update/ holds', ver)
