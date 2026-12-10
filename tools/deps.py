# what a source file (or a command) drags in, and what goes if it's left out. object level, from nm on the PC app build
# usage: python3 tools/deps.py list                 (every object with its size and what only it keeps alive)
#        python3 tools/deps.py <name or path>       (volume, area, src/engine/cas/integrate/hyper.c ...)
# needs make pc first. an object counts as kept alive while some other live object has an undefined symbol it defines
import os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
FLAGS = ["-std=c99", "-DCOMPILE_PC", "-DED_REDO", "-Isrc/engine", "-Isrc"]

def has_source(o):
    # the .d next to it names the source first, an object left from before a file moved has none that exists
    try:
        deps = open(o[:-2] + ".d").read().replace("\\\n", " ").split(":", 1)[1].split()
    except (OSError, IndexError):
        return False
    return bool(deps) and os.path.exists(deps[0])

def objects():
    found = []
    for base in ("build-pc/obj-flux", "build-pc/obj"):
        for d, _, files in os.walk(base):
            found += [os.path.join(d, f) for f in files if f.endswith(".o") and has_source(os.path.join(d, f))]
    return found

def symbols(path):
    out = subprocess.run(["nm", "-g", path], capture_output=True, text=True).stdout.split("\n")
    defined, undefined = set(), set()
    for l in out:
        p = l.split()
        if len(p) == 2 and p[0] == "U":
            undefined.add(p[1])
        elif len(p) == 3 and p[1] in "TDBRCSTVW":
            defined.add(p[2])
    return defined, undefined

def graph():
    objs = objects()
    # one engine copy and one app copy of some names, the app's own objects win for the app link
    main = os.path.join(tempfile.mkdtemp(prefix="deps_"), "main_pc.o")
    subprocess.run(["gcc", "-c", "src/main_pc.c"] + FLAGS + ["-o", main], check=True, capture_output=True)
    objs = [o for o in objs if "pc/main.o" not in o and "pc/tests.o" not in o] + [main]
    owner, edges = {}, {}
    syms = {o: symbols(o) for o in objs}
    for o in objs:
        for s in syms[o][0]:
            owner.setdefault(s, o)
    for o in objs:
        edges[o] = {owner[s] for s in syms[o][1] if s in owner and owner[s] != o}
    return objs, edges, main

def alive(edges, roots, gone):
    seen, todo = set(), [r for r in roots if r not in gone]
    while todo:
        o = todo.pop()
        if o in seen:
            continue
        seen.add(o)
        todo += [n for n in edges[o] if n not in gone and n not in seen]
    return seen

def size(o):
    return os.path.getsize(o)

def main():
    if len(sys.argv) < 2:
        sys.exit("usage: python3 tools/deps.py list | <name or path>")
    objs, edges, main_o = graph()
    every = alive(edges, [main_o], set())
    if sys.argv[1] == "list":
        rows = []
        for o in sorted(every):
            if o == main_o:
                continue
            lost = every - alive(edges, [main_o], {o})
            rows.append((sum(size(x) for x in lost), o, len(lost)))
        for total, o, n in sorted(rows, reverse=True):
            print("%8d B  %3d objects  %s" % (total, n, o))
        return
    want = sys.argv[1]
    hit = [o for o in objs if o.endswith("/" + os.path.basename(want).replace(".c", "") + ".o") or want.replace(".c", ".o") in o]
    if not hit:
        sys.exit("no object for " + want + ", make pc first?")
    for o in hit:
        lost = every - alive(edges, [main_o], {o})
        print("%s needs:" % o)
        for n in sorted(edges[o]):
            print("   ", n)
        print("leaving it out also drops (%d B of objects, -O1 -g so only a ranking):" % sum(size(x) for x in lost))
        for n in sorted(lost):
            print("   ", n)

main()
