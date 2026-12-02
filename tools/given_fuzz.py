# given( against real functions: facts and a target made from a function with a known antiderivative, the app's answer checked
# against the true integral when the facts reach the target's ends (a graph on the ends, an edge per fact), 'undetermined' when they don't
# with the word limits as the last argument: limit facts about f and g (small whole values at x = 2) and a target made of the limit laws, a zero bottom must be refused
# usage: python3 tools/given_fuzz.py seed count [build-pc/fluxion-desktop] [limits]
import math, os, random, subprocess, sys, tempfile

random.seed(int(sys.argv[1]))
count = int(sys.argv[2])
limits = 'limits' in sys.argv[3:]
app = os.path.abspath(next((a for a in sys.argv[3:] if a != 'limits'), 'build-pc/fluxion-desktop'))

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

def limit_case(d):
    # values 0..5 so no minus is typed, f and g at x = 2. the target in typed text and as python
    fv, gv = random.randint(0, 5), random.randint(0, 5)
    shapes = [('2f+g', lambda f, g: 2 * f + g), ('f*g', lambda f, g: f * g), ('f*f+3g', lambda f, g: f * f + 3 * g),
              ('f/g', lambda f, g: f / g), ('(f+g)/(g+1)', lambda f, g: (f + g) / (g + 1)), ('sqrt(f*f)+g', lambda f, g: math.sqrt(f * f) + g),
              ('f/(f+g)+x', lambda f, g: f / (f + g) + 2), ('x*f+g', lambda f, g: 2 * f + g)]
    text, fn = random.choice(shapes)
    q = 'given(limit(f,x,2)=%d,limit(g,x,2)=%d,limit(%s,x,2))' % (fv, gv, text)
    got = run(q, d)
    try:
        want = fn(fv, gv)
    except ZeroDivisionError:
        want = None
    if want is None:
        ok = got.startswith('message: quotient')
    else:
        ok = got.startswith('answer: ') and abs(eval_answer(got[8:]) - want) < 1e-6
    return ok, q, got, want

def eval_answer(t):
    # ((3)/(4)) or 10 or 5.5
    t = t.replace('(', '').replace(')', '')
    if '/' in t:
        a, b = t.split('/')
        return float(a) / float(b)
    return float(t)

bad = 0
with tempfile.TemporaryDirectory(prefix='given_') as d:
    for n in range(count):
        if limits:
            ok, q, got, want = limit_case(d)
            if not ok:
                bad += 1
                print('BAD', q, '->', got, 'want', want)
            continue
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
