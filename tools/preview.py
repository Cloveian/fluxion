# web/preview.png, the picture a shared link shows: web/preview.html (the pitch and both calcs side by side with a few
# demo answers typed in, no buttons) in headless chromium at 1280x720 and 3x. needs web/build (make web), chromium, magick,
# and the network once for the page's fonts. the demos run on chromium's virtual clock, so it doesn't take a minute
#
#   python3 tools/preview.py

import os, socket, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "web")
OUT = os.path.join(WEB, "preview.png")
BUDGET = 60000  # ms of the page's time before the shot, the scripts take about 17 s of it

if not os.path.exists(os.path.join(WEB, "build", "fluxion.js")):
    sys.exit("no web/build, make web first")

with socket.socket() as s:
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
server = subprocess.Popen([sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1"], cwd=WEB,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    time.sleep(1)
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, "shot.png")
        subprocess.run(["chromium", "--headless=new", "--no-sandbox", "--disable-gpu", "--hide-scrollbars",
                        f"--user-data-dir={tmp}/profile", f"--screenshot={raw}", "--window-size=1280,720",
                        "--force-device-scale-factor=3", f"--virtual-time-budget={BUDGET}",
                        f"http://127.0.0.1:{port}/preview.html"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["magick", raw, "-strip", "-define", "png:compression-level=9", OUT], check=True)
    print(f"{OUT}: {os.path.getsize(OUT)} bytes")
finally:
    server.terminate()
    server.wait()
