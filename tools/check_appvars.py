# the installer's appvars must be named PREFIX + index exactly, the installer builds those names and looks them up (8 characters at most, the OS cuts the rest)
# usage: python3 tools/check_appvars.py bin-installer FLUXAP   (make installer runs it)
import glob, os, sys

folder, prefix = sys.argv[1], sys.argv[2]
found = {}
for f in glob.glob(os.path.join(folder, prefix + '*.8xv')):
    d = open(f, 'rb').read()
    name = d[60:68].split(b'\0')[0].decode('ascii')
    found[name] = f
n = len(found)
bad = 0
if n == 0:
    print(f"no {prefix}*.8xv in {folder}")
    bad = 1
if len(prefix) + len(str(n - 1)) > 8:
    print(f"prefix {prefix} + index up to {n - 1} is over 8 characters, the installer can't look the last ones up")
    bad = 1
for i in range(n):
    want = prefix + str(i)
    if want not in found:
        print(f"no appvar named {want} (names are {sorted(found)})")
        bad = 1
if bad:
    sys.exit(1)
print(f"{n} appvars, {prefix}0 to {prefix}{n - 1}, names fine")
