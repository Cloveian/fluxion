# given( against real functions: facts and a target made from a function with a known antiderivative, the app's answer checked
# against the true integral when the facts reach the target's ends (a graph on the ends, an edge per fact), 'undetermined' when they don't
# usage: python3 tools/given_fuzz.py seed count [build-pc/fluxion-desktop]
import math, os, random, subprocess, sys, tempfile

random.seed(int(sys.argv[1]))
count = int(sys.argv[2])
app = os.path.abspath(sys.argv[3] if len(sys.argv) > 3 else 'build-pc/fluxion-desktop')

# f is the unknown letter, the true function behind it is what the facts are computed from: integral of x^2 + 1, e^x and x + 2 from a to b
truth = [lambda a, b: (b ** 3 - a ** 3) / 3 + (b - a),
         lambda a, b: math.exp(b) - math.exp(a),
         lambda a, b: (b * b - a * a) / 2 + 2 * (b - a)]

def reaches(edges, a, b):
    parent = {}
    def find(x):
        parent.setdefault(x, x)
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    for p, q in edges:
        parent[find(p)] = find(q)
    return find(a) == find(b)

def run(text, d):
    r = subprocess.run([app, '--png', os.path.join(d, 'o.png'), 'type:' + text, 'key:enter'], capture_output=True, text=True,
                       cwd=d, timeout=60, env=dict(os.environ, FLX_ANSWER='1'))
    for line in (r.stdout + r.stderr).split('\n'):
        if line.startswith('answer: ') or line.startswith('message: '):
            return line
    return ''

bad = 0
with tempfile.TemporaryDirectory(prefix='given_') as d:
    for n in range(count):
        t = random.choice(truth)
        nfacts = random.randint(1, 4)
        facts, edges = [], []
        for _ in range(nfacts):
            a, b = sorted(random.sample(range(0, 7), 2))
            facts.append('integral(f,x,%d,%d)=%.6f' % (a, b, t(a, b)))
            edges.append((a, b))
        ta, tb = random.sample(range(0, 7), 2)
        text = 'given(' + ','.join(facts) + ',integral(f,x,%d,%d))' % (ta, tb)
        got = run(text, d)
        if reaches(edges, ta, tb):
            ok = False
            if got.startswith('answer: '):
                try:
                    ok = abs(float(got[8:]) - t(ta, tb)) < 1e-3
                except ValueError:
                    ok = False
        else:
            ok = got == 'message: undetermined'
        if not ok:
            bad += 1
            print('BAD', text, '->', got, 'want', 'undetermined' if not reaches(edges, ta, tb) else t(ta, tb))
print(bad, 'bad of', count, '(seed %s)' % sys.argv[1])
