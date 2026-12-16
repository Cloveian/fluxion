# random expressions through build-pc/fluxion, checked numerically against sympy
# usage: python3 tools/fuzz.py [count] [seed] [pos|any] [simplify|expand|factor|derivative|integral|solve|limit|critical|system|tangent|extrema|inflect|increasing|implicit|average|area|mvt|continuous|volume|absolute|initial|normal|riemann|linear|newton|paste|pastex|definition|delta] [-v]   (pos = letters only get positive test points)
# the last twenty run the app itself (build-pc/fluxion-app, FLX_ANSWER prints what it says) and check that aggainst sympy
import os, random, re, subprocess, sys, tempfile
from fractions import Fraction
import sympy as sp
from sympy.parsing.sympy_parser import parse_expr, standard_transformations, implicit_multiplication_application, convert_xor

count = int(sys.argv[1]) if len(sys.argv) > 1 else 300
seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
mode = sys.argv[3] if len(sys.argv) > 3 else "any"
cmd = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] != "-v" else "simplify"
random.seed(seed)

X, Y = sp.symbols("X Y")
tr = standard_transformations + (implicit_multiplication_application, convert_xor)
rootf = lambda n, v: v ** (1 / sp.sympify(n))
Nn = sp.Symbol("N", integer=True)
names = {"N": Nn, "rootf": rootf, "i": sp.I, "X": X, "Y": Y, "e": sp.E, "ln": sp.log, "abs": sp.Abs, "sign": sp.sign, "sqrt": sp.sqrt, "asin": sp.asin, "acos": sp.acos, "atan": sp.atan, "sec": sp.sec, "csc": sp.csc, "cot": sp.cot, "logb": lambda v, b: sp.log(v, b)}

def leaf():
    return random.choice(["X", "X", "Y", "2", "3", "5", "1/2", "3/4", "e", "pi"])

def gen(d):
    if d == 0:
        return leaf()
    k = random.random()
    a, b = gen(d - 1), gen(d - 1)
    if k < 0.2: return f"({a})+({b})"
    if k < 0.35: return f"({a})_({b})"
    if k < 0.55: return f"({a})*({b})"
    if k < 0.65: return f"({a})/({b})"
    if k < 0.72: return f"({a})^{random.choice(['2', '3', '(1/2)', '(1/3)', '(-1)'])}"
    if k < 0.76: return f"sqrt(({a})*({b}))"
    if k < 0.78: return f"sqrt(-({a}))"
    if k < 0.8: return f"sqrt(({a})/({b}))"
    if k < 0.81: return f"sqrt(({a})^2)"
    if k < 0.82: return f"(({a})^2)^(1/2)"
    if k < 0.84: return f"sqrt({a})"
    if k < 0.88: return f"ln({a})"
    if k < 0.91: return f"abs({a})"
    if k < 0.93: return f"sin({a})"
    if k < 0.94: return f"tan({a})"
    if k < 0.96: return f"e^({a})"
    if k < 0.98: return f"({a})^({b})"
    return f"cos({a})"

FUNCS = ["sinh", "cosh", "tanh", "sqrt", "ln", "abs", "sign", "asin", "acos", "atan", "logb", "sec", "csc", "cot", "sin", "cos", "tan"]
def make_tok(letters):
    return re.compile("(?:" + "|".join(FUNCS) + r"|root|pi|e|i|" + letters + r")|\d+(?:\.\d+)?|[-+*/^()_,]")

TOK = make_tok("X|Y|N")
ATOM = r"(?:[\w.]+(?:\((?:[^()]|\([^()]*\))*\))?|\((?:[^()]|\([^()]*\))*\))"

def to_sympy(s):
    # outputs run letters together (Xpi, 3rootX, pie), so tokenize first
    toks = TOK.findall(s)
    if "".join(toks) != s:
        raise ValueError("untokenized")
    out = ""
    for t in toks:
        if t in FUNCS: out += t
        elif t == "_": out += "-"
        elif t == "root": out += " root "
        else: out += " " + t + " "
    out = re.sub("(" + "|".join(FUNCS) + r")\s*", r"\1", out)
    out = re.sub("(" + ATOM + r")\s*root\s*(" + ATOM + ")", r"rootf(\1,\2)", out)
    e = parse_expr(out, local_dict=names, transformations=tr)
    # odd roots of negatives are real here (3root(-8) is -2), sympy's x**(1/3) is the complex one
    return e.replace(lambda t: t.is_Pow and t.exp.is_Rational and t.exp.q > 1 and t.exp.q % 2 == 1,
                     lambda t: sp.real_root(t.base, t.exp.q) ** t.exp.p)

def gen_int():
    # the integrals a calc 1 class has: x^k times something, trig powers, 1/(quadratic), sums of those
    k, a, b = random.randint(1, 3), random.randint(1, 4), random.randint(-3, 3) or 1
    return random.choice([
        f"X^{k}*e^X", f"X^{k}*sin(X)", f"X^{k}*cos({a}X)", "X*ln(X)", f"X^{k}*ln(X)", "atan(X)", f"{a}X*e^({b}X)",
        f"sin(X)^{k + 1}", f"cos(X)^{k + 1}", f"sin({a}X)^2", f"cos({a}X)^3", f"sin(X)^2*cos(X)", "sin(X)*cos(X)",
        f"1/(X^2_{a * a})", f"1/(X^2+{a + b + 4}X+{a + 1})", f"1/(X^2+{a * a})", f"X/(X^2+{a})", f"({a}X+{b})/(X^2_1)", f"1/(X^3_X)",
        f"sqrt({a}X+{b + 4})", f"{a}X*sqrt(X^2+{a})", f"e^({a}X)*{b}", f"{a}/(X+{b + 4})", f"X^{k}+{a}X+{b}", f"tan(X)", f"sec(X)^2",
        f"X^{k + 2}*e^X", f"e^({a}X)*sin({abs(b)}X)", f"e^({a}X)*cos({abs(b)}X)", f"X*atan({a}X)", f"abs({a}X+{b})", f"ln(X)^{k + 1}", f"X*ln(X)^2",
        f"1/(X^2+{a}X+{a + 2})", f"1/(X^2+X_{a})", f"(2X+{b})/(X^2+X+{a})", f"X^2/(X^2+{a})", f"X^3/(X^2+{a})", f"sqrt({a + 3}_X^2)",
        f"sqrt(X^2+{a})", f"1/sqrt(X^2+{a})", f"1/sqrt({a + 3}_X^2)", f"tan(X)^{k + 1}", f"sec(X)^3", f"sin(X)^2*cos(X)^2", f"asin(X)", f"sec(X)", f"cot(X)^{k + 1}", f"csc(X)^3", f"sec(X)^{k + 2}", f"sin({a}X)^2*cos({a}X)^2", f"sin(X)^2*cos(X)^4", f"tan({a}X)^2",
        f"1/sqrt(X^2+{a * 2}X+{a * a + 4})", f"sqrt(X^2+{a * 2}X+{a * a + 3})", f"sqrt(X^2_{a + 1})/X", f"X^2/sqrt({a + 1}_X^2)", f"1/(X^2*sqrt(X^2+{a}))",
        f"X^2/sqrt(X^2_{a + 1})", f"sqrt({a + 1}_X^2)/X^2", f"1/(X^2+{a})^(3/2)", f"1/(X^2_{a + 1})^(3/2)", f"cos(X)^3/sin(X)^2", f"cos(X)^2/sin(X)^2", f"1/cos(X)^4", f"sin(X)^2/cos(X)^4",
        f"1/(X^2+{a})^2", f"({a}X+{b})/(X^2+{a + 1})^2", f"1/({a}X^2+{abs(b) + 3})^2",
        f"1/(1+sin({a}X))", f"1/(1_cos({a}X+1))",
        f"e^(-{a}X)*sin({abs(b) + 1}X)", f"cos({abs(b) + 1}X)/e^({a}X)", f"sin(X)/e^X", f"X*e^(-X)*sin(X)", f"(sin(X)+cos(X))/e^X", f"X*cos(X)/e^X",
        f"X*cos({a + 1}X)/e^X", f"X*sin({a + 1}X)/e^({a}X)", f"X^2*cos(X)*e^(-{a}X)", f"{a + 1}*sin(X)/e^X",
        f"1/({a}+sin(X)^2)", f"1/({a + 1}_cos({a}X+1)^2)", f"sin(X)^2/({a}+cos(X)^2)", f"1/({a + 1}sin({a}X)^2+cos({a}X)^2)", f"cos(X)^2/({a}+sin(X)^2)",
        f"abs(X)*X^{k}", f"abs({a}X+{b})*(X+{a})", f"abs(X_{a})*X^2", f"{a}*abs(X+{a})*(X^2_1)",
        f"1/(1+X^({a}/3))", f"sqrt(X)/(X+{a})", f"X^(1/3)/({a}+X^(1/3))", f"1/(X^(1/3)+X^(1/2))", f"X^(3/2)/(X+{a})", f"1/(X+X^(3/5))",
        f"1/(X^3*(X+{a})^2)", f"(X+{a})/(X^2*(X_1)^2*(X+2))", f"1/(X^3*(X+{a})^3)", f"X/((X_1)^3*(X^2+{a}))", f"1/(X^2*({a + 1}+{a + 2}X)^3)", f"1/(X^3*(X^4+{a}))",
        f"cosh({a}X)^2", f"sinh(X)^{k + 1}", f"1/cosh({a}X)", f"tanh({a}X)^{k}", f"e^({a}X)*sinh({a + 1}X)", f"1/({a + 1}+cosh(X))", f"sinh({a}X)*cosh({a + 1}X)", f"X*sinh({a}X)",
        f"sec(X)^2/tan(X)", f"sec({a}X+1)^2/({a}+tan({a}X+1)^2)", f"sec(X)^2*tan(X)^{k + 1}", f"sec(X)^2*sqrt(tan(X))", f"csc(X)^2*cot(X)^{k}",
        f"(X+{a})^2*(1_X)^(1/3)", f"X^3/(X+{a})^(1/3)", f"X/({a}X+1)^(1/4)", f"X^2*({a + 1}X+{a})^(1/5)", f"X^2/(X+{a})^(1/3)",
        f"1/(X^2*({a + 1}+{a + 2}X))", f"1/(X*({a}+{a + 1}X)^2)", f"({a}X+1)/((2X+{a})^2*(3X_1))", f"1/(X^3*({a + 1}X_{a}))",
        f"sin({a + 1}X)*cos(X)", f"cos({a + 1}X)*cos({a}X+1)", f"sin({a}X)*sin({a + 2}X)",
        f"sqrt(X)/(X+{a})", f"X/sqrt(X+{a})", f"X^2*sqrt({a}X+1)", f"1/({a}+sqrt(X))", f"sqrt({a}X+1)/(X+1)", f"X^2/sqrt(X+{a})", f"X^3/sqrt({a}X+1)", f"(X^2+{a})^2*(X_{b})",
        f"asin(X)^2", f"X^2*asin(X)", f"X^2*acos(X)", f"X*acos(X)*sqrt(1_X^2)", f"acos(X)^2", f"acos(X)*sqrt(1_X^2)", f"X*acos(X)^2",
        f"atan(X)/X^2", f"ln(X)/X^{k + 1}", f"atan({a}X)/X^2", f"ln(X)/sqrt(X)",
        f"X/(X^4+{a})", f"X^3/(X^8+{a})", f"X^5/(X^4+{a})", f"X/sqrt({a + 1}_X^4)",
        f"1/(X*(X_{a})^2)", f"1/(X^2*(X+{a}))", f"({a}X+{b})/((X_1)^2*(X+{a + 2}))", f"X/((X+{a})^3)", f"1/(X^2*(X^2+{a}))", f"1/((X+1)^2*(X^2+{a}))", f"(X^2+{a})/(X*(X_1)^2)",
        f"1/(X*(X^2+{a}))", f"1/(X^4_{a * a})", f"({a}X+{b})/((X_1)*(X^2+{a + 1}))", f"1/(X^3+{a}X)", f"{b}/({a + 1}X^3+{a + 1}X)",
        f"1/({a + 2}+cos(X))", f"1/({a + 2}+sin({a}X))", f"1/({a + 2}+{a}cos(X))", f"1/(sin(X)+cos(X))", f"1/({a}+{b + 4}cos(X))",
        f"tan(X)^{k + 1}*sec(X)^{k}", f"tan({a}X)^{k + 1}*sec({a}X)^2", f"cot(X)^{k + 1}*csc(X)^{k}", f"(sin(X)+cos(X))^{k + 1}", f"1/(sec(X)+2)", f"(1+sec(X))^2",
        f"({b}X+1)/(X^2+{2 * a}X+{a * a + 1})^2", f"1/({a}X^2+{2 * a}X+{a + 1})^2",
        f"sin(2X)/({a}+cos(X))", f"sin(2X)/({a + 1}+sin(X))", f"cos(2X)/sin(X)", f"sin(2X)*e^(sin(X))",
        f"cos(ln(X))", f"sin(ln(X))", f"X*cos(ln(X))", f"X^{k}*sin(ln(X))",
        f"X*e^({a}X)*sin(X)", f"X*e^X*cos({a}X)", f"X^2*e^X*sin(X)", f"({a}X+{b})*e^X*cos(X)",
        f"X^2/(X^2+{a})^2", f"({a}X^2+X)/(X^2+X+{a + 1})^2", f"X^3/(X^2+{a})^2", f"(X^2+{b})/(X^2+{2 * a}X+{a * a + 1})^2",
        f"sin(X)*cos(X)*e^({a}X)", f"X*sin({a}X)*cos({a}X)*e^X", f"X^{k}*sin(X)*cos(X)",
        f"e^({a}X)*sin({abs(b) + 1}X)^3", f"e^(-{a}X)*cos(X)^3", f"cos({a}X)^5/e^X", f"1/(X^4+1)", f"X^2/(X^4+1)", f"{a}/(X^4+1)", f"({a}X^2+{b})/(X^4+1)",
        f"1/(1+e^X)", f"e^X/({a}+e^(2X))", f"1/(e^X+e^(-X))", f"1/(1+e^({a}X))", f"e^(2X)/(e^X+{a})",
    ])

def nz(lo, hi):
    return random.choice([v for v in range(lo, hi + 1) if v])

def gen_eq():
    # equations (left minus right) the solver has a method for, roots are what a class would ask for
    a, b, c, d = nz(1, 4), nz(-6, 6), nz(-6, 6), nz(-5, 5)
    p, q = nz(-3, 3), nz(2, 4)
    return random.choice([
        f"{a}X^2+{b}X+{c}", f"{a}X+{b}_{c}X+{d}", f"X^3_{b}X^2+{c}X_{d}", f"(X_{b})(X+{c})(X_{d})", f"({a}X+{b})({d}X_{c})",
        f"X^4_{a + 3}X^2+{abs(c) % 3 + 2}", f"({a}X+{b})/({abs(c) % 3 + 1}X+{d})_{p}", f"1/(X_{b})+1/(X+{abs(c) + 1})_{p}",
        f"sqrt({a}X+{abs(b) + 3})_({p}X+{d})", f"sqrt(X+{abs(a)})+sqrt(X)_{abs(b) % 4 + 1}", f"sqrt(X+{abs(b)})_X",
        f"({a}X+{b + 8})^(1/3)_{abs(c)}", f"{a}e^({p}X)_{abs(c) + 1}", f"e^(2X)_{a}e^X+{abs(b)}", f"ln(X+{abs(a) + 1})_{p}",
        f"ln(X)+ln(X+{abs(a)})_{abs(b) % 3 + 1}", f"abs({a}X+{b})_{abs(c) + 1}", f"abs(X_{b})_abs(X+{c})", f"abs(X)_{a}X_{abs(d)}",
        f"2^X_{abs(a) + 5}", f"{a}^X_{abs(b) + 1}", f"sin({a}X)_{p}/{q}", f"cos(X)_{p}/{q}", f"tan(X)_{p}", f"2sin(X)^2_sin(X)_1",
        f"sin(X)^2_{abs(p)}/{q}", f"cos(X)^2_cos(X)", f"sin(X)_cos(X)", f"sin(2X)_sin(X)", f"X^2_{a}X_{abs(b)}X",
        f"X^5+{a}X+{b}", f"cos(X)_X/{q}", f"e^X+{a}X_{abs(b)}", f"ln(X)+{a}X_{abs(c)}", f"X*e^X_{abs(d)}", f"tan(X)_{a}X", f"X^5_{a}X^2_{abs(b)}",
        f"sin(X)_X/{q + 2}", f"e^X_{a}X^2", f"X^4+X_{abs(c) + 1}",
    ])

def solve_check(expr, roots):
    f = to_sympy(expr)
    fam = any("N" in r for r in roots)
    vals = []
    for r in roots:
        v = to_sympy(r)
        vals.append(v)
        if abs(complex(v.subs(Nn, 0).evalf()).imag) > 1e-9:
            return f"root {r} isn't real"
        for k in ((-1, 0, 1, 2) if fam else (0,)):
            vv = complex((f.subs(X, v.subs(Nn, k)) if fam else f.subs(X, v)).evalf())
            if abs(vv) > 1e-6 or vv != vv:
                return f"root {r} gives {vv:.3g}" + (f" at N={k}" if fam else "")
    if fam:
        return None
    truth = sp.solveset(f, X, sp.S.Reals)
    if not isinstance(truth, sp.FiniteSet):
        return None
    # solveset has roots of the combined ln(x)+ln(x+4) the real function isn't defined at
    def defined(t):
        if abs(complex(f.subs(X, t).evalf()).imag) > 1e-9:
            return False
        return all(complex(a.args[0].subs(X, t).evalf()).real >= 0 for a in f.atoms(sp.log))
    tv = sorted(float(t) for t in truth if defined(t))
    gv = sorted(float(v.evalf()) for v in vals)
    gv = [g for i, g in enumerate(gv) if i == 0 or abs(g - gv[i - 1]) > 1e-9]
    if len(tv) != len(gv) or any(abs(x - y) > 1e-6 for x, y in zip(tv, gv)):
        return f"missed or extra: want {tv}"
    return None

def gen_sys():
    # two equations in X and Y (each is left minus right): lines, a line and a circle / hyperbola / parabola
    a, b, c, d, e, f = nz(1, 4), nz(-4, 4), nz(-6, 6), nz(1, 4), nz(-4, 4), nz(-6, 6)
    r = nz(2, 6)
    return random.choice([
        (f"{a}X+{b}Y_{c}", f"{d}X_{abs(e)}Y+{f}"), (f"X+{a}Y_{c}", f"{b}X+{b * a}Y_{f}"), (f"{a}X+{b}Y_{c}", f"X_{d}Y_{e}"),
        (f"X^2+Y^2_{r * r}", f"X+{a}Y_{c}"), (f"X^2+Y^2_{r * r}", f"X_{d}Y"), (f"X^2+Y^2_{r * r}", f"{a}X+{d}Y_{abs(c)}"),
        (f"X*Y_{c}", f"X_Y_{e}"), (f"X*Y_{c}", f"X+Y_{f}"), (f"Y_X^2_{c}", f"Y_{a}X_{b}"), (f"Y_X^2+{abs(c)}", f"X+Y_{f}"),
        (f"X^2_Y^2_{r}", f"X+Y_{d}"), (f"{a}X^2+Y^2_{abs(c) + 4}", f"Y_{d}X"),
        (f"X^2+Y^2_{r * r}", f"X^2_Y_{c}"), (f"{a}X^2+{d}Y^2_{abs(c) + 6}", f"X+Y_{e}"), (f"X*Y_{c}", f"X^2+Y^2_{abs(f) + 5}"),
        (f"X^2+Y^2_{r * r}", f"X*Y_{c}"), (f"X^2_Y_{c}", f"Y^2_X_{f}"),
    ])

def sys_check(e1, e2, sets):
    f1, f2 = to_sympy(e1), to_sympy(e2)
    real = []
    for sx, sy in sets:
        vx, vy = to_sympy(sx), to_sympy(sy)
        for f in (f1, f2):
            v = complex(f.subs({X: vx, Y: vy}).evalf())
            if abs(v) > 1e-6 or v != v:
                return f"set X={sx} Y={sy} gives {v:.3g}"
        cx, cy = complex(vx.evalf()), complex(vy.evalf())
        if abs(cx.imag) < 1e-9 and abs(cy.imag) < 1e-9:
            real.append((round(cx.real, 6), round(cy.real, 6)))
    truth = set()
    for s in sp.solve([f1, f2], [X, Y], dict=True):
        if X in s and Y in s:
            cx, cy = complex(s[X].evalf()), complex(s[Y].evalf())
            if abs(cx.imag) < 1e-9 and abs(cy.imag) < 1e-9:
                truth.add((round(cx.real, 6), round(cy.real, 6)))
    if truth != set(real):
        return f"missed or extra: want {sorted(truth)} got {sorted(set(real))}"
    return None

def gen_lim():
    # calc 1 limits: holes, sin(x)/x kinds at 0, rational / exp / root at inf, a few with no two-sided limit
    a, b, c = nz(1, 4), nz(-4, 4), nz(-4, 4)
    return random.choice([
        (f"((X_{a})(X+{b}))/((X_{a})(X+{c}))", str(a)), (f"(X^2_{a * a})/(X_{a})", str(a)), (f"sin({a}X)/({abs(b)}X)", "0"),
        (f"(1_cos({a}X))/X^2", "0"), (f"(e^({a}X)_1)/X", "0"), (f"ln(1+{a}X)/X", "0"), (f"(sqrt(X+{a * a})_{a})/X", "0"),
        (f"tan({a}X)/X", "0"), (f"({a}X^2+{b}X+1)/({abs(c)}X^2+X+{a})", "inf"), (f"({a}X^3+X)/({abs(b)}X^2+1)", "inf"),
        ("X^2/e^X", "inf"), ("X*e^(0_X)", "inf"), (f"sqrt(X^2+{a}X)_X", "inf"), (f"(1+{a}/X)^X", "inf"), ("ln(X)/X", "inf"),
        (f"{a}X*sin(1/X)", "inf"), (f"1/(X_{a})", str(a)), (f"1/(X_{a})^2", str(a)), (f"abs(X_{a})/(X_{a})", str(a)),
        (f"({a}X+{b})/(X_{c})", str(c)), (f"(sqrt(X+{a * a})_{a})/(X+{b})", "0"),
        (f"(tan({a}X)_sin({a}X))/X^3", "0"), (f"(e^({a}X)_e^({b}X))/X", "0"), (f"({abs(a) + 1}^X_1)/X", "0"), (f"(1+{a}X)^(1/X)", "0"),
        (f"ln(1+{a}X)/ln(1+{b}X)", "0"), (f"asin({a}X)/X", "0"), (f"(sin(X)_X)/X^3", "0"), (f"(cosh({a}X)_1)/X^2", "0"), (f"(sqrt(1+{a}X)_1)/X", "0"),
        (f"atan({a}X)/({b}X)", "0"), (f"X^(1/X)", "inf"), (f"(1+{abs(a)}/X)^({abs(b)}X)", "inf"), (f"ln(X)/sqrt(X)", "inf"), (f"(X^2+{a}X)/(e^X)", "inf"),
        (f"({a}X+{b}sin(X))/({abs(c)}X+cos({a}X))", "inf"), (f"({a}X^2+sin(X))/({abs(c)}X+cos(X))", "inf"), (f"(X+sin(X))/({abs(c)}X^2+cos(X))", "inf"),
    ] + one_sided(a))

def one_sided(a):
    # the same kinds with a side picked: |x|/x and 1/x at a point, e^(1/x), roots and logs from the right
    side = random.choice(["1", "-1"])
    return [(f"abs(X_{a})/(X_{a})", str(a), side), (f"1/(X_{a})", str(a), side), ("e^(1/X)", "0", side), ("atan(1/X)", "0", side),
            ("1/X^2", "0", side), ("sqrt(X)", "0", "1"), ("ln(X)", "0", "1"), ("X*ln(X)", "0", "1"), ("X^X", "0", "1"),
            (f"(X^2_{a * a})/abs(X_{a})", str(a), side), ("sin(X)/abs(X)", "0", side), (f"ln(abs(X_{a}))", str(a), side)]

def lim_check(expr, pt, out, side=None):
    f = to_sympy(expr)
    where = {"inf": sp.oo}.get(pt) or sp.Integer(pt)
    sides = ["+", "-"]
    if pt == "inf":
        sides = ["-"]
    elif side:
        sides = ["+" if side == "1" else "-"]
    vals = [sp.limit(f, X, where, dir=d) for d in sides]
    if any(v.has(sp.nan) or v.has(sp.I) or v.has(sp.AccumBounds) for v in vals):
        return "skip"
    dne = len(vals) == 2 and vals[0] != vals[1]
    gave_up = out.startswith("limit(")
    if dne:
        return None if gave_up or out == "dne" else f"sympy says no limit ({vals[0]} / {vals[1]}), got {out}"
    if out == "dne":
        return f"sympy has a limit ({vals[0]}), got dne"
    if gave_up:
        return "skip"
    want = vals[0]
    if out in ("inf", "-inf"):
        return None if want == (sp.oo if out == "inf" else -sp.oo) else f"want {want}, got {out}"
    got = to_sympy(out)
    if want in (sp.oo, -sp.oo) or abs(complex((got - want).evalf())) > 1e-6:
        return f"want {want}, got {out}"
    return None

def gen_fn():
    # functions a calc 1 class asks critical points of
    a, b, c = nz(1, 4), nz(-5, 5), nz(-5, 5)
    return random.choice([
        f"X^3_{3 * a}X", f"X^3+{a}X^2_{b}X", f"X^4_{2 * a}X^2+{c}", f"{a}X^2+{b}X+{c}", f"X^3_{3 * a}X^2+{b}", f"X*e^(0_{a}X)", f"X*e^({a}X)",
        "X^2*e^(0_X)", f"X/(X^2+{a})", f"(X^2+{a})/X", f"X^2/(X_{a})", "X*ln(X)", "ln(X)/X", "sin(X)+X", "X_2sin(X)", "cos(X)^2", f"sqrt(X)_{a}X",
        "X^(2/3)", f"X^3/(X^2+{a})", f"abs(X_{a})", f"e^X_{a}X", f"X^5_5X^4", f"(X_{a})^2*(X+{abs(b) + 1})",
    ])

def critical_check(f_str, roots):
    # roots of f' as solve gives them, against sympy's *dih*rivative of f
    f = to_sympy(f_str)
    d = sp.diff(f, X)
    fam = any("N" in r for r in roots)
    for r in roots:
        v = to_sympy(r)
        if abs(complex(v.subs(Nn, 0).evalf()).imag) > 1e-9:
            return f"root {r} isn't real"
        for k in ((0, 1) if fam else (0,)):
            vv = complex(d.subs(X, v.subs(Nn, k)).evalf())
            if abs(vv) > 1e-6 or vv != vv:
                return f"f'({r}) = {vv:.3g}"
    if fam:
        return None
    truth = sp.solveset(d, X, sp.S.Reals)
    if not isinstance(truth, sp.FiniteSet):
        return None
    def defined(t):
        try:
            dv = complex(d.subs(X, t).evalf())
            return abs(complex(f.subs(X, t).evalf()).imag) < 1e-9 and dv == dv
        except Exception:
            return False
    tv = sorted(float(t) for t in truth if defined(t))
    gv = sorted(float(to_sympy(r).evalf()) for r in roots)
    gv = [g for i, g in enumerate(gv) if i == 0 or abs(g - gv[i - 1]) > 1e-9]
    if len(tv) != len(gv) or any(abs(x - y) > 1e-6 for x, y in zip(tv, gv)):
        return f"missed or extra: want {tv}"
    return None

APP = ("tangent", "extrema", "inflect", "increasing", "implicit", "average", "area", "mvt", "continuous", "volume", "absolute", "initial", "normal", "riemann", "linear", "newton", "paste", "definition", "delta")

def gen_implicit():
    a, b = nz(2, 9), nz(2, 9)
    return random.choice([
        "X^2+Y^2=25", f"X^2+XY+Y^2={a}", f"XY={a}", f"X^2/{a}+Y^2/{b}=1", f"Y^3+X^2Y={a}", f"X*Y^2+X^2*Y={a}", "e^(XY)=X+Y", f"X^2_Y^2={a}", f"Y^2=X^3+{a}", f"X^3+Y^3={a}XY",
    ])

def app_text(s):
    # the pasted form the app reads, a minus for the _ and lower case
    return s.replace("_", "-").lower()

def app_answers(command):
    # what the app says to a command, ("answer" | "message", text) a line each. FLX_ANSWER makes it print them (shell/app.c)
    with tempfile.TemporaryDirectory(prefix="fz_") as d:
        p = subprocess.run([os.path.abspath("build-pc/fluxion-app"), "--png", os.path.join(d, "o.png"), "--scale", "1", "clip:" + command, "on+v", "enter"],
                           capture_output=True, text=True, timeout=30, cwd=d, env=dict(os.environ, FLX_ANSWER="1"))
    return re.findall(r"^(answer|message): (.*)$", p.stdout, re.M)

def top_split(s):
    parts, depth, cur = [], 0, ""
    for ch in s:
        if ch == "," and depth == 0:
            parts.append(cur); cur = ""; continue
        depth += ch == "("
        depth -= ch == ")"
        cur += ch
    return parts + [cur]

def fval(f, x):
    # f at X = x as a real number, None where it isnt one
    try:
        c = complex(f.subs(X, x).evalf())
    except Exception:
        return None
    return c.real if abs(c.imag) < 1e-9 and c == c and abs(c) < 1e9 else None

def far(a, b, tol=1e-6):
    # relative past 1, absolute under it. a nan is never far
    return abs(a - b) > tol * max(1, abs(b))

def tangent_point(f):
    d = sp.diff(f, X)
    pts = [-2, -1, 0, 1, 2, 3]
    random.shuffle(pts)
    return next((a for a in pts if fval(f, a) is not None and fval(d, a) is not None), None)

def tangent_check(f, a, lines, normal=False):
    if len(lines) != 1 or lines[0][0] != "answer":
        return f"said {lines}"
    slope = sp.diff(f, X).subs(X, a)
    if normal and slope == 0:    # straight up
        got = re.match(r"^[Xx]\s*=(.*)$", lines[0][1])
        gv = fval(to_sympy(got.group(1)), 0) if got else None
        return None if gv is not None and not far(gv, float(a), 1e-9) else f"want x = {a}, got {lines[0][1]}"
    m = re.match(r"^[Yy]\s*=(.*)$", lines[0][1])
    if not m:
        return f"no y = in {lines[0][1]}"
    g = to_sympy(m.group(1))
    want = f.subs(X, a) - (X - a) / slope if normal else f.subs(X, a) + slope * (X - a)
    for px in (-3.1, -1.3, 0.7, 2.2):
        gv, wv = fval(g, px), fval(want, px)
        if gv is None or wv is None or far(gv, wv):
            return f"at X={px}: want {wv}, got {gv}"
    return None

def turn_kind(d, x, inflection):
    # what f' (f'' for an inflection) does at x, by its sign either side
    s1, s2 = fval(d, x - 1e-3), fval(d, x + 1e-3)
    if s1 is None or s2 is None:
        return None
    if s1 * s2 < 0:
        return "inflection" if inflection else "max" if s1 > 0 else "min"
    return None

def turning_check(f, lines, inflection):
    d = sp.diff(f, X, 2 if inflection else 1)
    got = []
    family = False
    for kind, text in lines:
        if kind == "message":
            if "can't tell" in text:
                return "skip"
            continue
        m = re.match(r"(?i)^(max|min|inflection)\((.*)\)$", text)
        xy = top_split(m.group(2)) if m else []
        if len(xy) != 2:
            return f"can't read {text}"
        xe, ye = to_sympy(xy[0]), to_sympy(xy[1])
        if xe.has(Nn):  # a family (max(2Npi+pi/4, sqrt(2))): each N from -2 to 2 is a turn of that kind
            family = True
            for nv in (-2, -1, 0, 1, 2):
                xv, yv = fval(xe.subs(Nn, nv), 0), fval(ye.subs(Nn, nv), 0)
                fx = fval(f, xv) if xv is not None else None
                if yv is None or fx is None or far(fx, yv):
                    return f"{text}: N = {nv}, f there is {fx} not {yv}"
                if abs(fval(d, xv) or 0) > 1e-6 or turn_kind(d, xv, inflection) != m.group(1).lower():
                    return f"{text}: N = {nv}, it's {turn_kind(d, xv, inflection)} there"
            continue
        xv, yv = fval(xe, 0), fval(ye, 0)
        fx = dx = None
        if xv is not None:
            fx, dx = fval(f, xv), fval(d, xv)
        if yv is None or fx is None or far(fx, yv):
            return f"{text}: f there is {fx}"
        if dx is not None and abs(dx) > 1e-6:  # no slope at all (|x| at 0) is a turn too, the sign check below
            return f"{text}: the slope there is {dx}"
        if dx is None and turn_kind(d, xv, inflection) is None:  # sympy gives x^(2/3) a complex value left of 0, nothing to judge by
            return "skip"
        if turn_kind(d, xv, inflection) != m.group(1).lower():
            return f"{text}: it's {turn_kind(d, xv, inflection)} there"
        if dx is not None:
            got.append(round(xv, 6))
    if family:  # every point of a family checked, the list of them isn't compared
        return None
    truth = sp.solveset(d, X, sp.S.Reals)
    if not isinstance(truth, sp.FiniteSet):
        return None
    want = []
    for t in truth:
        tv = float(t)
        if fval(f, tv) is not None and turn_kind(d, tv, inflection) is not None:
            want.append(round(tv, 6))
    if sorted(got) != sorted(want):
        return f"want X = {sorted(want)}, got {sorted(got)}"
    return None

def intervals(text):
    out = []
    if text.strip().lower() == "true":  # everywhere
        return [(-1e9, 1e9)]
    if text.strip().lower() == "false":  # none
        return out
    for piece in re.split(r"(?i)or", text):
        piece = piece.strip()
        for pat, lo, hi in ((r"^X<(.+)$", None, 1), (r"^X>(.+)$", 1, None), (r"^(.+)<X<(.+)$", 1, 2)):
            m = re.match(pat, piece)
            if m:
                out.append((-1e9 if lo is None else fval(to_sympy(m.group(lo)), 0), 1e9 if hi is None else fval(to_sympy(m.group(hi)), 0)))
                break
        else:
            raise ValueError(f"can't read {piece}")
    return out

def increasing_check(f, lines):
    d = sp.diff(f, X)
    inc, dec = [], []
    for kind, text in lines:
        m = re.match(r"(?i)^(increasing|decreasing)(.*)$", text) if kind == "answer" else None
        if not m:
            return "skip"
        rest = m.group(2).strip().lower()
        (inc if m.group(1).lower() == "increasing" else dec).extend([(-1e9, 1e9)] if rest == "all reals" else intervals(m.group(2)))
    edges = [e for iv in inc + dec for e in iv]
    for _ in range(16):
        px = random.uniform(-6, 6)
        dv = fval(d, px)
        if dv is None or any(abs(px - e) < 1e-2 for e in edges):
            continue
        up, down = any(lo < px < hi for lo, hi in inc), any(lo < px < hi for lo, hi in dec)
        if up and down or up and dv < 0 or down and dv > 0 or not up and not down and abs(dv) > 1e-6:
            said = ("increasing" if up else "") + ("decreasing" if down else "") or "nothing"
            return f"at X={px:.3f} f' is {dv:.4g}, it says {said}"
    return None

def implicit_check(eq, lines):
    if len(lines) != 1 or lines[0][0] != "answer":
        return "skip"
    m = re.match(r"(?i)^d(\w)/d(\w)\s*=(.*)$", lines[0][1])
    if not m:
        return f"can't read {lines[0][1]}"
    num, den = sp.Symbol(m.group(1).upper()), sp.Symbol(m.group(2).upper())
    left, right = eq.split("=")
    F = to_sympy(left) - to_sympy(right)
    g = to_sympy(m.group(3))
    want = -sp.diff(F, den) / sp.diff(F, num)
    checked = 0
    for _ in range(6):
        x0 = random.uniform(-3, 3)
        try:  # a point on the curve, y found numerically from a few guesses
            y0 = sp.nsolve(F.subs(X, x0), Y, random.uniform(-4, 4))
        except Exception:
            continue
        at = {X: x0, Y: y0}
        gv, wv = complex(g.subs(at).evalf()), complex(want.subs(at).evalf())
        if abs(wv) > 1e6 or wv != wv:
            continue
        checked += 1
        if far(gv, wv, 1e-5):
            return f"at ({x0:.3f}, {y0}) want {wv:.5g}, got {gv:.5g}"
    return None if checked else "skip"

def gen_poly(deg):
    # a polynomial in X with small whole coefficients, _ for a minus
    out = ""
    for p in range(deg, -1, -1):
        c = nz(-4, 4) if p == deg else random.choice([0, 0, nz(-5, 5)])
        if c:
            x = "X^" + str(p) if p > 1 else "X" if p == 1 else ""
            out += ("+" if c > 0 else "_") + str(abs(c)) + x
    return out.lstrip("+")

def poly_roots(d, lo=None, hi=None):
    # real roots of the polynomial d, strictly between lo and hi when given
    return sorted({round(float(r), 9) for r in sp.real_roots(sp.Poly(d, X)) if lo is None or lo < float(r) < hi})

def area_pieces(d, lo, hi):
    # sum of |d| between the edges, d a polynomial, numerically
    roots = poly_roots(d, lo, hi)
    edges = roots if lo is None else [lo] + roots + [hi]
    total = 0.0
    for l, h in zip(edges, edges[1:]):
        total += abs(float(sp.integrate(d, (X, l, h))))
    return total, len(edges)

def average_check(f, a, b, lines):
    if len(lines) != 1 or lines[0][0] != "answer":
        return "skip"
    m = re.match(r"(?i)^average\s*=(.*)$", lines[0][1])
    if not m:
        return f"can't read {lines[0][1]}"
    gv = fval(to_sympy(m.group(1)), 0)
    want = float(sp.Integral(f, (X, a, b)).evalf(15)) / (b - a)
    return None if gv is not None and not far(gv, want, 1e-6) else f"want {want:.6g}, got {gv}"

def area_check(f, g, bounds, lines):
    if len(lines) != 1:
        return "skip"
    kind, text = lines[0]
    lo, hi = bounds if bounds else (None, None)
    want, edges = area_pieces(sp.expand(f - g), lo, hi)
    if kind == "message":
        return None if (("cross fewer" in text or "under 2" in text) and edges < 2) or (text.startswith("f = g") and want == 0) else f"said {text}, want {want:.6g}"
    m = re.match(r"(?i)^area\s*=(.*)$", text)
    gv = fval(to_sympy(m.group(1)), 0) if m else None
    return None if gv is not None and not far(gv, want, 1e-6) else f"want {want:.6g}, got {text}"

def absolute_check(f, a, b, lines, roots=None):
    # the ends and the real roots of f' in between (roots when the caller has them, f a polynimial otherwise), the biggest and smallest of f at those, and every point that gets there
    pts = [a, b] + (poly_roots(sp.expand(sp.diff(f, X)), a, b) if roots is None else roots)
    vals = [float(f.subs(X, p)) for p in pts]
    top, bottom = max(vals), min(vals)
    got = {"max": [], "min": []}
    for _, text in lines:
        m = re.match(r"(?i)^absolute (max|min)\((.*)\)$", text)
        if not m:
            return f"can't read {text}"
        x, y = (fval(to_sympy(p), 0) for p in top_split(m.group(2)))
        if x is None or y is None:
            return f"can't read {text}"
        got[m.group(1).lower()].append((x, y))
    for kind, want in (("max", top), ("min", bottom)):
        ends = [p for p, v in zip(pts, vals) if not far(v, want, 1e-9)]
        if not got[kind] or any(far(y, want, 1e-6) for _, y in got[kind]):
            return f"{kind} should be {want:.6g}, got {got[kind]}"
        if len({round(float(p), 6) for p in ends}) != len({round(x, 6) for x, _ in got[kind]}) and top != bottom:
            return f"{kind} should be at {ends}, got {got[kind]}"
    return None

def initial_check(g, order, conds, lines):
    # f from f' or f'' and its conditions, sympy solves for the constants and the two are compared at a few points
    C0, C1 = sp.symbols("C0 C1")
    G1 = sp.integrate(g, X)
    if order == 1:
        F = G1 + C0
        eqs = [F.subs(X, conds[0]) - conds[1]]
    else:
        F = sp.integrate(G1, X) + C1 * X + C0
        a, A = conds[0], conds[1]
        eqs = [F.subs(X, a) - A, (sp.diff(F, X).subs(X, a) - conds[2]) if len(conds) == 3 else (F.subs(X, conds[2]) - conds[3])]
    sol = sp.solve(eqs, [C0, C1] if order == 2 else [C0], dict=True)[0]
    want = F.subs(sol)
    if len(lines) != 1:
        return f"said {lines}"
    m = re.match(r"(?i)^f\s*=(.*)$", lines[0][1])
    if not m:
        return f"can't read {lines[0][1]}"
    got = to_sympy(m.group(1))
    for px in (-2.5, 0.5, 1.5, 3.25):
        if far(complex(got.subs(X, px)).real, float(want.subs(X, px)), 1e-6):
            return f"want {want}, got {m.group(1)}"
    return None

def riemann_check(f, a, b, n, side, lines):
    # n rectangles, heights from the left ends, middles or right ends, summed exactly
    w = sp.Rational(b - a, n)
    want = sum(f.subs(X, a + (i + sp.Rational(side + 1, 2)) * w) for i in range(n)) * w
    m = re.match(r"(?i)^sum\s*=(.*)$", lines[0][1]) if len(lines) == 1 else None
    gv = fval(to_sympy(m.group(1)), 0) if m else None
    return None if gv is not None and not far(gv, float(want), 1e-9) else f"want {want}, got {lines}"

def linear_check(f, a, x0, lines):
    # line, estimate and actual, each read at 0.7 (the last two have no x in them)
    line = f.subs(X, a) + sp.diff(f, X).subs(X, a) * (X - a)
    want = [line, line.subs(X, x0), f.subs(X, x0)]
    if len(lines) != 3:
        return f"want 3 lines, got {lines}"
    for got, w in zip(lines, want):
        v = fval(to_sympy(re.sub(r"(?i)^[a-z ]*=", "", got[1])), 0.7)
        if v is None or far(v, float(w.subs(X, 0.7)), 1e-6):
            return f"want {w}, got {got[1]}"
    return None

def gen_paste(depth):
    # plain arithmetic as someone would paste it: + - * / ^, brackets, 2! 3! 4!
    if depth == 0 or random.random() < 0.25:
        return str(random.choice([1, 1, 2, 3, 4, 5, 7, 10, 12]))
    op = random.choice(["+", "-", "*", "*", "/", "^", "(", "!"])
    if op == "(":
        return "(" + gen_paste(depth - 1) + ")"
    if op == "!":
        return random.choice(["2", "3", "4"]) + "!"
    a, b = gen_paste(depth - 1), gen_paste(depth - 1)
    return f"({a})^{random.choice([2, 3])}" if op == "^" else a + op + b

def paste_value(e):
    # the same text worked out with exact fractions, None when it isn't a small number
    py = re.sub(r"(\d)!", lambda m: str({2: 2, 3: 6, 4: 24}[int(m.group(1))]), e).replace("^", "**")
    try:
        v = eval(re.sub(r"(\d+)", r"Fraction(\1)", py), {"Fraction": Fraction})
    except ZeroDivisionError:
        return None
    return v if abs(v) < 10 ** 12 else None

def paste_check(want, lines):
    # one integer or fraction line that is the value of the text
    m = re.match(r"^(-?\d+)(?:\)/\((\d+))?$", lines[0][1].replace("((", "").replace("))", "")) if len(lines) == 1 else None
    got = Fraction(int(m.group(1)), int(m.group(2) or 1)) if m else None
    return None if got == want else f"want {want}, got {lines}"

def definition_check(f, lines):
    # three lines, the last one is f' (compared at a few points)
    if len(lines) != 3:
        return f"want 3 lines, got {lines}"
    got = to_sympy(re.sub(r"(?i)^[^=]*=", "", lines[2][1]))
    d = sp.diff(f, X)
    for x in (0.7, -1.3, 2.1):
        v, w = fval(got, x), fval(d, x)
        if v is None or w is None or far(v, w, 1e-6):
            return f"want {d}, got {lines[2][1]}"
    return None

def delta_check(f, a, dx, lines):
    # dy and the real change, constants
    if len(lines) != 2:
        return f"want 2 lines, got {lines}"
    want = [sp.diff(f, X).subs(X, a) * dx, f.subs(X, a + dx) - f.subs(X, a)]
    for line, w in zip(lines, want):
        v = fval(to_sympy(re.sub(r"(?i)^[a-z ]*=", "", line[1])), 0)
        if v is None or far(v, float(w), 1e-6):
            return f"want {w}, got {line[1]}"
    return None

def newton_check(f, x1, n, lines):
    # x2 to xn by the same ituration in floats. a refusal is fine where f' is 0 or it ran off
    x, d, want = float(x1), sp.diff(f, X), []
    for _ in range(n - 1):
        slope = float(d.subs(X, x))
        if abs(slope) < 1e-12 or abs(x) > 1e9:
            return None if lines and lines[0][0] == "message" else f"want a refusal, got {lines}"
        x -= float(f.subs(X, x)) / slope
        want.append(x)
    if len(lines) != len(want) or any(l[0] != "answer" for l in lines):
        return f"want {want}, got {lines}"
    for line, w in zip(lines, want):
        if far(float(re.sub(r"(?i)^[a-z0-9 ]*=", "", line[1])), w, 1e-4):    # the app evaluates in floats, about 7 digits
            return f"want {want}, got {lines}"
    return None

def volume_want(f, g, a, b, c, shells):
    # exact, a polynomial integrand a gap at a time (gaps cut at the crossings), the radius on top read off in the middle
    ds = [f - g] if shells else [f - g, f - c, g - c, f + g - 2 * c]    # last one: radii equal across the axis
    edges = sorted({a, b} | {r for d in ds if sp.expand(d) != 0 for r in poly_roots(d, a, b)})
    total = 0
    for l, h in zip(edges, edges[1:]):
        m = sp.Rational(str(l)) / 2 + sp.Rational(str(h)) / 2
        if shells:
            p = sp.expand((X - c) * (f - g))
            piece = p if p.subs(X, m) > 0 else -p
        else:
            u, w = sp.expand(f - c), sp.expand(g - c)
            um, wm = u.subs(X, m), w.subs(X, m)
            if um * wm < 0:
                piece = u ** 2 if um ** 2 > wm ** 2 else w ** 2
            else:
                piece = u ** 2 - w ** 2 if abs(um) > abs(wm) else w ** 2 - u ** 2
        total += sp.integrate(sp.expand(piece), (X, l, h))
    return float((2 if shells else 1) * sp.pi * total)

def volume_check(f, g, a, b, c, shells, lines):
    if len(lines) != 2:
        return "skip"
    m = re.match(r"(?i)^v\s*=(.*)$", lines[1][1])
    gv = fval(to_sympy(m.group(1)), 0) if m else None
    want = volume_want(f, g, a, b, c, shells)
    return None if gv is not None and not far(gv, want, 1e-6) else f"want {want:.6g}, got {lines[1][1]}"

def mvt_check(f, a, b, lines):
    d = sp.expand(sp.diff(f, X) - (f.subs(X, b) - f.subs(X, a)) / (b - a))
    if d == 0:
        return None if lines and "any c" in lines[0][1] else f"said {lines}"
    want = poly_roots(d, a, b)
    if lines and lines[0][0] == "message":
        return None if not want and "no c" in lines[0][1] else f"said {lines[0][1]}, want {want}"
    got = []
    for kind, text in lines:
        m = re.match(r"(?i)^c\s*=(.*)$", text)
        if not m:
            return f"can't read {text}"
        got += [fval(to_sympy(p), 0) for p in top_split(m.group(1))]
    if len(got) != len(want) or any(g is None or far(g, w) for g, w in zip(sorted(got), want)):
        return f"want c = {want}, got {sorted(got)}"
    return None

def continuous_pair():
    k = nz(-3, 3)
    return random.choice([
        (f"X^2_{k}X+{nz(1, 5)}", nz(-3, 3)), (f"(X^2_{k * k})/(X_{k})", k), (f"(X^2_{k * k})/(X_{k})", k + 1), ("abs(X)/X", 0), ("X/abs(X)", 0),
        (f"1/(X_{k})", k), (f"1/(X_{k})^2", k), (f"abs(X_{k})", k), ("sin(X)/X", 0), ("e^(1/X)", 0), ("(1_cos(X))/X", 0), (f"(X^3_{k * k * k})/(X_{k})", k),
    ])

def continuous_check(f, a, lines):
    if len(lines) != 4:
        return "skip"
    left, right = sp.limit(f, X, a, "-"), sp.limit(f, X, a, "+")
    try:
        val = f.subs(X, a)
        val = None if val.has(sp.zoo, sp.nan, sp.oo, -sp.oo) else val
    except Exception:
        val = None
    if left.is_finite and right.is_finite and left == right:
        want = "continuous" if val is not None and sp.simplify(val - left) == 0 else "removable"
    elif left.is_finite and right.is_finite:
        want = "jump"
    else:
        want = "infinite"
    return None if want in lines[3][1].lower() else f"want {want}, got {lines[3][1]}" # "DISCONTINUITY: JUMP"

def run(expr):
    if cmd == "limit":
        expr = f"limit({expr[0]},X,{expr[1]}{',' + expr[2] if len(expr) > 2 else ''})"
    if cmd == "solve":
        p = subprocess.run(["build-pc/fluxion", "solve", expr], capture_output=True, text=True, timeout=20)
        return re.findall(r"^Root: (.*)$", p.stdout, re.M), re.findall(r"^Numeric: (.*)$", p.stdout, re.M)
    if cmd == "pastex":
        # simplify shapes pasted into the app, its one answer line
        lines = app_answers(app_text(expr))
        return lines[0][1] if len(lines) == 1 and lines[0][0] == "answer" else None
    if cmd == "integral":
        expr = f"integral({expr},X)"
    p = subprocess.run(["build-pc/fluxion", "simplify" if cmd in ("integral", "limit") else cmd, expr] + (["X"] if cmd == "derivative" else []), capture_output=True, text=True, timeout=20)
    m = re.search(r"^Output: (.*)$", p.stdout, re.M)
    return m.group(1) if m else None

def points():
    for _ in range(4):
        if mode == "pos":
            yield random.uniform(0.2, 4), random.uniform(0.2, 4)
        else:
            yield random.uniform(-4, 4), random.uniform(-4, 4)

def val(f, px, py):
    try:
        v = complex(f.subs({X: px, Y: py}).evalf())
    except Exception:
        return None
    return v

bad, why, fat, skipped, ok = [], [], [], 0, 0
mine = open(os.environ["FUZZ_LIST"]).read().split() if os.environ.get("FUZZ_LIST") else []  # integrands to check instead of random ones, one a line (integral only)
if mine: count = len(mine)
for i in range(count):
    if cmd in APP:
        label, lines = "?", []
        try:
            if cmd == "implicit":
                label = gen_implicit()
                lines = app_answers(f"implicit({app_text(label)},y,x)")
                problem = implicit_check(label, lines)
            elif cmd in ("average", "mvt"):
                label = gen_poly(random.choice([2, 3, 3, 4]))
                f = to_sympy(label)
                a = nz(-3, 2)
                b = a + nz(1, 4)
                lines = app_answers(f"{cmd}({app_text(label)},{a},{b},x)")
                label = f"{label} from {a} to {b}"
                problem = average_check(f, a, b, lines) if cmd == "average" else mvt_check(f, a, b, lines)
            elif cmd == "area":
                label, other = gen_poly(random.choice([2, 2, 3])), gen_poly(random.choice([1, 2]))
                f, g = to_sympy(label), to_sympy(other)
                bounds = None
                call = f"area({app_text(label)},{app_text(other)})"
                if random.random() < 0.5:
                    bounds = (nz(-3, 0), nz(1, 4))
                    call = f"area({app_text(label)},{app_text(other)},{bounds[0]},{bounds[1]})"
                label = f"{label} and {other}" + (f" from {bounds[0]} to {bounds[1]}" if bounds else "")
                lines = app_answers(call)
                problem = area_check(f, g, bounds, lines)
            elif cmd == "initial":
                label = gen_poly(random.choice([1, 2, 3]))
                g = to_sympy(label)
                order = random.choice([1, 2, 2, 2])
                a = nz(-3, 3)
                conds = [a, nz(-9, 9)]
                if order == 2:
                    conds += [nz(-9, 9)] if random.random() < 0.5 else [a + nz(1, 3), nz(-9, 9)]
                lines = app_answers(f"initial({app_text(label)},{order},{','.join(str(c) for c in conds)})")
                label = f"f{chr(39) * order} = {label}, {conds}"
                problem = initial_check(g, order, conds, lines)
            elif cmd == "riemann":
                label = gen_poly(random.choice([1, 2, 3]))
                f = to_sympy(label)
                a = nz(-3, 1)
                b = a + nz(1, 4)
                n, side = random.randint(1, 8), random.choice([-1, 0, 1])
                lines = app_answers(f"riemann({app_text(label)},{a},{b},{n},{side})")
                label = f"{label} on [{a}, {b}], {n} rectangles, side {side}"
                problem = riemann_check(f, a, b, n, side, lines)
            elif cmd == "linear":
                label = gen_poly(random.choice([2, 3, 3, 4]))
                f = to_sympy(label)
                a, x0 = nz(-3, 3), sp.Rational(nz(-9, 9), 10)
                lines = app_answers(f"linear({app_text(label)},{a},{x0 if x0.q == 1 else float(x0)})")
                label = f"{label} at {a}, estimate at {x0}"
                problem = linear_check(f, a, x0, lines)
            elif cmd == "delta":
                label = gen_poly(random.choice([2, 3, 3, 4]))
                f = to_sympy(label)
                a, dx = nz(-3, 3), sp.Rational(nz(-9, 9), 10)
                lines = app_answers(f"delta({app_text(label)},{a},{float(dx)})")
                label = f"{label} at {a}, dx {dx}"
                problem = delta_check(f, a, dx, lines)
            elif cmd == "definition":
                label = gen_poly(random.choice([2, 3, 3, 4]))
                lines = app_answers(f"definition({app_text(label)},x)")
                problem = definition_check(to_sympy(label), lines)
            elif cmd == "paste":
                label = gen_paste(3)
                want = paste_value(label)
                if want is None:
                    skipped += 1
                    continue
                problem = paste_check(want, app_answers(label))
            elif cmd == "newton":
                label = gen_poly(random.choice([2, 3, 3, 4]))
                f = to_sympy(label)
                x1, n = nz(-4, 4), random.randint(2, 6)
                lines = app_answers(f"newton({app_text(label)},{x1},{n})")
                label = f"{label} from {x1}, up to x{n}"
                problem = newton_check(f, x1, n, lines)
            elif cmd == "absolute":
                label = gen_poly(random.choice([2, 3, 3, 4]))
                f = to_sympy(label)
                a = nz(-3, 1)
                b = a + nz(1, 4)
                lines = app_answers(f"absolute({app_text(label)},{a},{b})")
                label = f"{label} on [{a}, {b}]"
                problem = absolute_check(f, a, b, lines)
            elif cmd == "volume":
                # no cubics, their crossings are Cardano roots and the answer swells like area's does
                label, other = gen_poly(random.choice([1, 2, 2])), random.choice(["0", gen_poly(random.choice([1, 2]))])
                f, g = to_sympy(label), to_sympy(other)
                a = nz(-3, 0)
                b = nz(1, 4)
                shells = random.random() < 0.5
                c = random.choice([a - nz(1, 3), b + nz(1, 3)]) if shells else nz(-4, 4)
                call = f"volume({app_text(label)},{app_text(other)},{a},{b},{'x' if shells else 'y'}={c})"
                label = f"{label} and {other} from {a} to {b} about {'x' if shells else 'y'} = {c}"
                lines = app_answers(call)
                problem = volume_check(f, g, a, b, c, shells, lines)
            elif cmd == "continuous":
                label, a = continuous_pair()
                f = to_sympy(label)
                lines = app_answers(f"continuous({app_text(label)},{a},x)")
                label = f"{label} at {a}"
                problem = continuous_check(f, a, lines)
            else:
                label = gen_fn()
                f = to_sympy(label)
                if cmd in ("tangent", "normal"):
                    a = tangent_point(f)
                    if a is None:
                        skipped += 1; why.append((label, "no point to take it at")); continue
                    lines = app_answers(f"{cmd}({app_text(label)},{a},x)")
                    label = f"{label} at {a}"
                    problem = tangent_check(f, a, lines, cmd == "normal")
                else:
                    lines = app_answers(f"{cmd}({app_text(label)},x)")
                    problem = increasing_check(f, lines) if cmd == "increasing" else turning_check(f, lines, cmd == "inflect")
        except subprocess.TimeoutExpired:
            bad.append((label, "TIMEOUT", None)); continue
        except Exception as ex:
            skipped += 1; why.append((label, f"{lines} ({ex})")); continue
        if problem == "skip":
            skipped += 1; why.append((label, f"{lines}")); continue
        if problem: bad.append((label, [t for _, t in lines], problem))
        else: ok += 1
        continue
    if cmd == "system":
        e1, e2 = gen_sys()
        try:
            p = subprocess.run(["build-pc/fluxion", "system", e1, e2], capture_output=True, text=True, timeout=20)
        except subprocess.TimeoutExpired:
            bad.append((f"{e1}, {e2}", "TIMEOUT", None)); continue
        if "System: unknown" in p.stdout:
            skipped += 1; why.append((f"{e1}, {e2}", "can't solve")); continue
        if "System: all" in p.stdout:
            ok += 1; continue
        sets = re.findall(r"^Set: X=(\S+) Y=(\S+)$", p.stdout, re.M)
        try:
            problem = sys_check(e1, e2, sets)
        except Exception as ex:
            skipped += 1; why.append((f"{e1}, {e2}", f"{sets} ({ex})")); continue
        if problem: bad.append((f"{e1}, {e2}", sets, problem))
        else: ok += 1
        continue
    expr = mine[i] if mine else gen_int() if cmd == "integral" else gen_eq() if cmd == "solve" else gen_lim() if cmd == "limit" else gen(random.choice([1, 2, 2, 3]))
    if cmd == "critical":
        f_str = gen_fn()
        try:
            d = subprocess.run(["build-pc/fluxion", "simplify", f"deriv({f_str},X,X)"], capture_output=True, text=True, timeout=20)
            dm = re.search(r"^Output: (.*)$", d.stdout, re.M)
            if dm is None:
                skipped += 1; why.append((f_str, "no derivative")); continue
            p = subprocess.run(["build-pc/fluxion", "solve", dm.group(1)], capture_output=True, text=True, timeout=20)
            roots = re.findall(r"^Root: (.*)$", p.stdout, re.M)
        except subprocess.TimeoutExpired:
            bad.append((f_str, "TIMEOUT", None)); continue
        if roots == ["unknown"] or roots == ["all"]:
            skipped += 1; why.append((f_str, f"{dm.group(1)} -> {roots}")); continue
        if roots == ["none"]:
            roots = []
        try:
            problem = critical_check(f_str, roots)
        except Exception as ex:
            skipped += 1; why.append((f_str, f"{roots} ({ex})")); continue
        if problem: bad.append((f_str, roots, problem))
        else: ok += 1
        continue
    if cmd == "limit":
        try:
            out = run(expr)
            problem = lim_check(expr[0], expr[1], out, expr[2] if len(expr) > 2 else None) if out is not None else "skip"
        except subprocess.TimeoutExpired:
            bad.append((expr, "TIMEOUT", "timeout")); continue
        except Exception as ex:
            skipped += 1; why.append((expr, f"{ex}")); continue
        if problem == "skip":
            skipped += 1; why.append((expr, f"{out}")); continue
        if problem: bad.append((expr, out, problem))
        else: ok += 1
        continue
    if cmd == "solve":
        try:
            roots, nums = run(expr)
        except subprocess.TimeoutExpired:
            bad.append((expr, "TIMEOUT", None)); continue
        if roots == ["unknown"] and nums:  # the numeric last resort, each one has to be a zero
            f = to_sympy(expr)
            worst = max(abs(complex(f.subs(X, sp.Float(n)).evalf())) for n in nums)
            if worst > 1e-3 * (1 + max(abs(float(n)) for n in nums)) ** 5:
                bad.append((expr, nums, f"numeric root gives {worst:.3g}")); continue
            ok += 1; continue
        if roots == ["unknown"]:
            skipped += 1; why.append((expr, "can't solve")); continue
        if roots == ["none"]:
            roots = []
        try:
            problem = None if roots == ["all"] else solve_check(expr, roots)
        except Exception as ex:
            skipped += 1; why.append((expr, f"{roots} ({ex})")); continue
        if problem: bad.append((expr, roots, problem))
        else: ok += 1
        continue
    try:
        out = run(expr)
    except subprocess.TimeoutExpired:
        bad.append((expr, "TIMEOUT", None)); continue
    if out is None:
        skipped += 1; why.append((expr, "no output")); continue  # oom or parse failure
    try:
        fi, fo = to_sympy(expr), to_sympy(out)
        if cmd == "derivative":
            fi = sp.diff(fi, X)
    except Exception as ex:
        skipped += 1; why.append((expr, f"{out} ({ex})")); continue
    worst = None
    for px, py in points():
        a, b = val(fi, px, py), val(fo, px, py)
        if cmd == "integral":  # the answer's slope should be the integrand (the constant doesn't show), abs has no clean *dih*rivative
            lo, hi = val(fo, px - 1e-5, py), val(fo, px + 1e-5, py)
            b = (hi - lo) / 2e-5 if lo is not None and hi is not None else None
        if a is None or abs(a.imag) > 1e-9 or abs(a) > 1e8 or a != a:
            continue  # input not real here
        if b is None or abs(a - b) > 1e-4 * max(1, abs(a)):
            worst = (px, py, a, b); break
    if worst: bad.append((expr, out, worst))
    else:
        ok += 1
        if cmd in ("simplify", "expand", "factor") and len(out) > 2 * len(expr) + 60: fat.append((expr, out))  # right, just huge

print(f"{ok} ok, {len(bad)} wrong, {skipped} skipped of {count} (seed {seed}, {mode})")
if fat:
    print(f"{len(fat)} bloated (output over twice the input and 60 characters more)")
    shown = fat if "-v" in sys.argv else fat[:5]
    for expr, out in shown: print(f"  bloat {expr}\n    -> {out}")
if "-v" in sys.argv:
    for expr, r in why: print(f"  skipped {expr} -> {r}")
for expr, out, w in bad:
    if cmd in ("solve", "limit", "critical", "system") + APP:
        print(f"  {expr}\n    -> {out}\n    {w}"); continue
    print(f"  {expr}\n    -> {out}\n    at X={w[0]:.3f} Y={w[1]:.3f}: want {w[2]:.5g}, got {w[3]}" if w else f"  {expr} -> {out}")
