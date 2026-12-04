# runs the CE keys in web/feature-demos.txt (or web/demo.txt) through build-pc/fluxion-app and says what each one ends on
# usage: python3 tools/check_demos.py [feature|demo|nspire|nspire-demo] [name filter], make pc first (make build-pc/fluxion-app-nspire for the nspire ones). a demo that ends on a message, or on nothing, is probably stale. DEMO_PNG=dir also saves a picture of where each one ends
import os, re, subprocess, sys, tempfile

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
app = os.path.join(root, "build-pc", "fluxion-app")
which = sys.argv[1] if len(sys.argv) > 1 else "feature"
only = sys.argv[2].lower() if len(sys.argv) > 2 else ""
# feature, demo, nspire, nspire-demo, or the path of a file in feature-demos.txt's format
sets = {"feature": "feature-demos.txt", "demo": "demo.txt", "nspire": "feature-demos-nspire.txt", "nspire-demo": "demo-nspire.txt"}
if which in sets:
    path = os.path.join(root, "web", sets[which])
    if which.startswith("nspire"):
        app = os.path.join(root, "build-pc", "fluxion-app-nspire")
    which = "demo" if which.endswith("demo") else "feature"
else:
    path, which = which, "feature"

demos = []
for line in open(path, encoding="utf-8"):
    line = line.rstrip("\n")
    if not line.strip() or line.startswith("#"):
        continue
    if which == "feature":
        parts = line.split("|")
        name, keys = parts[0], parts[-1] if len(parts) > 1 else ""  # keys are the last field, the nspire file has no note
    else:
        name, _, keys = line.partition(":")
    demos.append((name.strip(), keys.strip()))

bad = 0
for name, keys in demos:
    if only and only not in name.lower():
        continue
    if not keys:
        print(f"-    {name}: no keys")
        continue
    with tempfile.TemporaryDirectory() as d:
        env = dict(os.environ, FLX_ANSWER="1", FLX_STEPS="1")
        shot = []
        if os.environ.get("DEMO_PNG"):  # a picture of where it ends, in that folder
            shot = ["png:" + os.path.join(os.environ["DEMO_PNG"], re.sub(r"\W+", "_", name) + ".png")]
        try:
            r = subprocess.run([app, "--png", "o.png", "--scale", "1"] + keys.split() + ["wait:1"] + shot, cwd=d, env=env,
                               capture_output=True, timeout=120)
            out = r.stdout.decode("utf-8", "replace") + r.stderr.decode("utf-8", "replace")
        except subprocess.TimeoutExpired:
            out = "message: TIMEOUT"
    lines = [l for l in out.splitlines() if re.match(r"(answer|message|steps)", l)]
    last = lines[-1] if lines else "(nothing)"
    flag = "ok  " if lines and not last.startswith("message") and "TIMEOUT" not in last else "??  "
    bad += flag == "??  "
    print(f"{flag} {name}: {last[:110]}")
print(f"{bad} to look at")
