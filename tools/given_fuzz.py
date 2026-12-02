# given( against real functions: facts and a target made from a function with a known antiderivative, the app's answer checked
# against the true integral when the facts reach the target's ends (a graph on the ends, an edge per fact), 'undetermined' when they don't
# with the word limits as the last argument: limit facts about f and g (small whole values at x = 2) and a target made of the limit laws, a zero bottom must be refused
# the word derivs: values and slopes of two polynomials f and g at x = 2 (and f's at g(2)) as facts, targets from the product, quotient, power and chain rules
# usage: python3 tools/given_fuzz.py seed count [build-pc/fluxion-desktop] [limits|derivs]
import math, os, random, subprocess, sys, tempfile

random.seed(int(sys.argv[1]))
count = int(sys.argv[2])
limits = 'limits' in sys.argv[3:]
derivs = 'derivs' in sys.argv[3:]
app = os.path.abspath(next((a for a in sys.argv[3:] if a not in ('limits', 'derivs')), 'build-pc/fluxion-desktop'))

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

def poly():
    # c0 + c1 x + c2 x^2 with small whole numbers, as a value / slope pair at any point
    c = [random.randint(0, 4), random.randint(0, 4), random.randint(0, 3)]
    return (lambda x: c[0] + c[1] * x + c[2] * x * x), (lambda x: c[1] + 2 * c[2] * x)

def deriv_case(d):
    f, df = poly()
    g, dg = poly()
    a = 2
    ga = g(a)
    facts = ['f(2)=%d' % f(a), 'deriv(f,x,2)=%d' % df(a), 'g(2)=%d' % g(a), 'deriv(g,x,2)=%d' % dg(a)]
    chain = random.random() < 0.5
    if chain:
        facts += ['f(%d)=%d' % (ga, f(ga)), 'deriv(f,x,%d)=%d' % (ga, df(ga))]
    random.shuffle(facts)
    shapes = [('f*g', lambda: df(a) * g(a) + f(a) * dg(a)), ('f+g', lambda: df(a) + dg(a)), ('2f+x*x', lambda: 2 * df(a) + 4),
              ('f*f', lambda: 2 * f(a) * df(a)), ('f/g', lambda: (df(a) * g(a) - f(a) * dg(a)) / g(a) ** 2 if g(a) != 0 else None),
              ('f*g*x', lambda: df(a) * g(a) * a + f(a) * dg(a) * a + f(a) * g(a)),
              ('f(g(x))', lambda: df(ga) * dg(a) if chain or ga == a else 'undetermined')]
    text, fn = random.choice(shapes)
    q = 'given(' + ','.join(facts) + ',deriv(%s,x,2))' % text
    got = run(q, d)
    want = fn()
    if want == 'undetermined':
        ok = got == 'message: undetermined'
    elif want is None:
        ok = got.startswith('message: quotient')
    else:
        ok = got.startswith('answer: ') and abs(eval_answer(got[8:]) - want) < 1e-6
    return ok, q, got, want

bad = 0
with tempfile.TemporaryDirectory(prefix='given_') as d:
    for n in range(count):
        if limits or derivs:
            ok, q, got, want = (limit_case if limits else deriv_case)(d)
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
