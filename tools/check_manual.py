# plays every example in docs/manual/*.md through the app and checks what it answers, so the manual can't say something the app doesn't do
# usage: python3 tools/check_manual.py build-pc/fluxion-desktop     (make test runs it)
# an example is a comment in the page, right next to the text it bacus: <!-- flx: type:2/3 key:right type:+1/4 key:enter => ((11)/(12)) -->
# the part before => is the script tokens (shell quoting, see keys_pc_script.c), after it the engine text of each answer it prints, ' | ' between several
import glob, os, re, shlex, subprocess, sys, tempfile

binary = os.path.abspath(sys.argv[1])
here = os.path.dirname(os.path.abspath(__file__))
pages = sorted(glob.glob(os.path.join(here, "..", "docs", "manual", "*.md")))
example = re.compile(r"<!--\s*flx:\s*(.*?)\s*=>\s*(.*?)\s*-->", re.S)
bad = total = 0

for page in pages:
    text = open(page, encoding="utf-8").read()
    for m in example.finditer(text):
        total += 1
        tokens = shlex.split(m.group(1))
        with tempfile.TemporaryDirectory() as folder:  # the app keeps its history in the folder it runs from
            run = subprocess.run([binary, "--png", "o.png", "--size", "640x400"] + tokens, cwd=folder, capture_output=True, text=True,
                                 env=dict(os.environ, FLX_ANSWER="1"), timeout=60)
        got = " | ".join(l[len("answer: "):] for l in run.stdout.splitlines() if l.startswith("answer: "))
        if got != m.group(2):
            bad += 1
            line = text[:m.start()].count("\n") + 1
            print(f"{os.path.basename(page)}:{line}: {m.group(1)}\n    wanted: {m.group(2)}\n    got:    {got}")

print(f"{total - bad} of {total} manual examples answer what the page says")
sys.exit(1 if bad else 0)
