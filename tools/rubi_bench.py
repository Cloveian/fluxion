# scores the CLI integrator on Rubi's integration test suite (Mathematica syntax, github.com/RuleBasedIntegration/MathematicaSyntaxTestSuite), answers checked by *dih*ferentiating with sympy
# usage: python3 tools/rubi_bench.py <rubi-tests-dir> [-n 400] [-j 8]    (build-pc/fluxion has to be built, results.txt and gaveup-all.txt go in the dir)
# only entries with plain numbers and the one variable x are scored, the suite's own antiderivative isn't used
import concurrent.futures, contextlib, glob, io, multiprocessing, os, random, re, signal, subprocess, sys, zlib
import sympy as sp
from sympy.parsing.sympy_parser import parse_expr, standard_transformations, implicit_multiplication

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
sys.argv, args = sys.argv[:1] + ["0"], sys.argv[1:]
with contextlib.redirect_stdout(io.StringIO()):
    import fuzz     # its Fluxion text -> sympy, importing it with a count of 0 runs nothing

limit = int(args[args.index("-n") + 1]) if "-n" in args else 400
workers = int(args[args.index("-j") + 1]) if "-j" in args else 8
rest = [a for i, a in enumerate(args) if a not in ("-n", "-j") and not (i and args[i - 1] in ("-n", "-j"))]
folder = rest[0]
binary = os.path.join(here, "..", "build-pc", "fluxion")

class Skip(Exception):
    pass

# reading the .m files

def read_entries(path):
    # top level {integrand, x, steps, antiderivative} entries, as four strings
    text = open(path, encoding="utf-8", errors="replace").read()
    text = re.sub(r"\(\*.*?\*\)", " ", text, flags=re.S).replace("\n", " ")
    out, depth, start, cuts = [], 0, 0, []
    for i, c in enumerate(text):
        if c in "{[(":
            depth += 1
            if depth == 1 and c == "{":
                start, cuts = i, []
        elif c in "}])":
            depth -= 1
            if depth == 0 and c == "}":
                parts, last = [], start + 1
                for k in cuts + [i]:
                    parts.append(text[last:k].strip())
                    last = k + 1
                if len(parts) == 4:
                    out.append(parts)
        elif c == "," and depth == 1:
            cuts.append(i)
    return out

# Mathematica -> sympy

MATH = {"Sin": "sin", "Cos": "cos", "Tan": "tan", "Cot": "cot", "Sec": "sec", "Csc": "csc",
        "Sinh": "sinh", "Cosh": "cosh", "Tanh": "tanh", "Coth": "coth", "Sech": "sech", "Csch": "csch",
        "ArcSin": "asin", "ArcCos": "acos", "ArcTan": "atan", "ArcCot": "acot", "ArcSec": "asec", "ArcCsc": "acsc",
        "ArcSinh": "asinh", "ArcCosh": "acosh", "ArcTanh": "atanh", "ArcCoth": "acoth", "ArcSech": "asech", "ArcCsch": "acsch",
        "Log": "log", "Sqrt": "sqrt", "Exp": "exp", "Abs": "Abs", "E": "E", "Pi": "pi", "x": "x"}
FX = fuzz.X     # the variable, shared with the parsed answers

def cheap_ok(s):
    # plain numbers and x only, on the text so symbolic entries never reach sympy
    return all(n in MATH for n in re.findall(r"[A-Za-z]\w*", s)) and not re.search(r"Log\[[^\[\]]*,", s)

def to_sympy_math(s):
    if not cheap_ok(s) or not re.fullmatch(r"[0-9A-Za-z+\-*/^()\[\]., ]+", s) or re.search(r"\.(?!\d)", s):
        raise Skip("symbolic")
    py = re.sub(r"[A-Za-z]\w*", lambda m: MATH[m.group(0)], s).replace("[", "(").replace("]", ")").replace("^", "**")
    local = {"x": FX, "E": sp.E, "pi": sp.pi, "Abs": sp.Abs}
    for n in MATH.values():
        if hasattr(sp, n):
            local.setdefault(n, getattr(sp, n))
    e = parse_expr(py, local_dict=local, transformations=standard_transformations + (implicit_multiplication,))
    if e.free_symbols != {FX} or e.has(sp.I) or e.has(sp.zoo) or e.has(sp.nan):
        raise Skip("not real in x")
    return e

# sympy -> Fluxion's text, fx() gives (text, precedence) with 0 sum, 1 negation, 2 product, 3 power, 4 atom

FUNC = {"sin": "sin", "cos": "cos", "tan": "tan", "sec": "sec", "csc": "csc", "cot": "cot", "sinh": "sinh", "cosh": "cosh", "tanh": "tanh",
        "asin": "asin", "acos": "acos", "atan": "atan", "asinh": "asinh", "acosh": "acosh", "atanh": "atanh", "log": "ln", "Abs": "abs"}
RECIP = {"sech": "cosh", "csch": "sinh", "coth": "tanh"}     # the CLI can't type these, 1/cosh is the same function

def wrap(tp, need):
    return tp[0] if tp[1] >= need else "(" + tp[0] + ")"

def neg_exp(x):
    return x.is_Rational and x < 0 or x.could_extract_minus_sign()

def fx(e):
    if e.is_Integer:
        return (str(e), 4 if e >= 0 else 1)
    if e.is_Rational:
        return (f"{abs(e.p)}/{e.q}" if e > 0 else f"-{abs(e.p)}/{e.q}", 2 if e > 0 else 1)
    if e.is_Float:
        return (str(e), 4 if e >= 0 else 1)
    if e == FX:
        return ("X", 4)
    if e == sp.E:
        return ("e", 4)
    if e == sp.pi:
        return ("pi", 4)
    if e.is_Add:
        terms = sp.Add.make_args(e)
        text = fx(terms[0])[0]
        for t in terms[1:]:
            if t.could_extract_minus_sign():
                text += "_" + wrap(fx(-t), 2)
            else:
                text += "+" + wrap(fx(t), 2)
        return (text, 0)
    if e.is_Mul:
        neg = e.could_extract_minus_sign()
        up, down = [], []
        for f in sp.Mul.make_args(-e if neg else e):
            if f.is_Rational:
                if f.p != 1:
                    up.append((str(f.p), 4))
                if f.q != 1:
                    down.append((str(f.q), 4))
            elif f.is_Pow and neg_exp(f.exp):
                down.append(fx(sp.Pow(f.base, -f.exp)))
            else:
                up.append(fx(f))
        text = "*".join(wrap(t, 2) for t in up) or "1"
        if len(down) == 1:
            text += "/" + wrap(down[0], 3)
        elif down:
            text += "/(" + "*".join(wrap(t, 2) for t in down) + ")"
        return (("-" + text) if neg else text, 1 if neg else 2)
    if e.func == sp.exp or e.is_Pow and e.base == sp.E:
        ex = e.args[0] if e.func == sp.exp else e.exp
        return ("e^" + wrap(fx(ex), 4), 3)
    if e.is_Pow:
        if e.exp == sp.Rational(1, 2):
            return ("sqrt(" + fx(e.base)[0] + ")", 4)
        if neg_exp(e.exp):
            return ("1/" + wrap(fx(sp.Pow(e.base, -e.exp)), 3), 2)
        ex = fx(e.exp)
        return (wrap(fx(e.base), 4) + "^" + (ex[0] if ex[1] == 4 else "(" + ex[0] + ")"), 3)
    name = e.func.__name__
    if name in FUNC and len(e.args) == 1:
        return (FUNC[name] + "(" + fx(e.args[0])[0] + ")", 4)
    if name in RECIP:
        return ("1/" + RECIP[name] + "(" + fx(e.args[0])[0] + ")", 2)
    raise Skip("function " + name)

# --- running and checking ---

class Late(Exception):
    pass

def alarm(sig, frame):
    raise Late()

def limited(secs, fn, *a):
    signal.signal(signal.SIGALRM, alarm)
    signal.alarm(secs)
    try:
        return fn(*a)
    finally:
        signal.alarm(0)

def cli(text):
    # (output, note), output None when there was none
    try:
        p = subprocess.run([binary, "simplify", f"integral({text},X)"], capture_output=True, text=True, timeout=20)
    except subprocess.TimeoutExpired:
        return None, "timeout"
    m = re.search(r"^Output: (.*)$", p.stdout, re.M)
    if m:
        return m.group(1), ""
    if "Success" not in p.stdout:
        lines = [l for l in p.stdout.split("\n") if l.strip() and not l.startswith("Parsing")]
        return None, "unparsed: " + (lines[0] if lines else f"rc {p.returncode}")
    return None, f"no output, rc {p.returncode}"

def check(f, out, seed):
    # derivative of the answer against the integrand where the integrand is real, gives "right" / "wrong: ..." / "unchecked: ..."
    F = fuzz.to_sympy(out)
    dF = sp.diff(F, FX)
    rnd = random.Random(seed)
    good, seen = 0, 0
    for _ in range(80):
        x = rnd.choice([rnd.uniform(-4, 4), rnd.uniform(0.05, 4), rnd.uniform(0.05, 1)])
        try:
            a = complex(f.evalf(30, subs={FX: sp.Float(x, 30)}))
        except Exception:
            continue
        if abs(a.imag) > 1e-9 * max(1, abs(a.real)) or abs(a) > 1e6 or a != a:
            continue
        try:
            if dF.has(sp.Derivative, sp.Subs):
                # abs and real roots don't differentiate in sympy, a *dih*ference quotient will do
                h = sp.Float("1e-12", 40)
                xs = sp.Float(x, 40)
                b = complex((F.evalf(40, subs={FX: xs + h}) - F.evalf(40, subs={FX: xs - h})) / (2 * h))
            else:
                b = complex(dF.evalf(30, subs={FX: sp.Float(x, 30)}))
        except Exception:
            continue
        if abs(b.imag) > 1e-9 * max(1, abs(b.real)) or b != b:
            seen += 1
            continue
        if abs(a.real - b.real) > 1e-5 * max(1, abs(a.real)):
            return f"wrong: at X={x:.6g} integrand {a.real:.10g}, derivative of the answer {b.real:.10g}"
        good += 1
        if good == 4:
            return "right"
    if good:
        return "right"
    return "unchecked: no point where both are real" + (" (derivative complex)" if seen else "")

def run(item):
    path, parts = item
    r = {"file": os.path.basename(path), "math": parts[0], "fx": "", "out": "", "verdict": "", "note": ""}
    try:
        f = limited(20, to_sympy_math, parts[0])
        r["fx"] = limited(20, fx, f)[0]
    except Skip as s:
        r["verdict"], r["note"] = "skipped", str(s)
        return r
    except Exception as ex:
        r["verdict"], r["note"] = "skipped", "convert: " + type(ex).__name__
        return r
    out, note = cli(r["fx"])
    r["out"] = out or ""
    if out is None:
        r["verdict"], r["note"] = ("unparsed" if note.startswith("unparsed") else "gave up"), note
    elif "integral(" in out:
        r["verdict"] = "gave up"
    else:
        try:
            v = limited(20, check, f, out, zlib.crc32(parts[0].encode()))
            r["verdict"], _, r["note"] = v.partition(": ")
        except Late:
            r["verdict"], r["note"] = "unchecked", "check timed out"
        except Exception as ex:
            r["verdict"], r["note"] = "unchecked", "answer not read back: " + type(ex).__name__
    return r

# --- main ---

files = sorted(glob.glob(os.path.join(folder, "*.m")))
items, total = [], {}
for path in files:
    es = read_entries(path)
    total[os.path.basename(path)] = len(es)
    items += [(path, e) for e in es if cheap_ok(e[0]) and e[1] == "x"]
print(f"{len(files)} files, {sum(total.values())} entries, {len(items)} with only x and plain numbers on the text level")
if len(items) > limit:
    items = sorted(random.Random(1).sample(items, limit), key=lambda it: files.index(it[0]))
    print(f"sampled {limit} of them (-n)")

with concurrent.futures.ProcessPoolExecutor(workers, mp_context=multiprocessing.get_context("fork")) as pool:
    results = list(pool.map(run, items, chunksize=1))

kinds = ["right", "wrong", "gave up", "unparsed", "unchecked", "skipped"]
per = {}
for r in results:
    per.setdefault(r["file"], dict.fromkeys(kinds, 0))[r["verdict"]] += 1
print(f"{'file':<12} {'entries':>7} " + " ".join(f"{k:>9}" for k in kinds))
for name in sorted(per):
    print(f"{name.split(' ')[0]:<12} {total[name]:>7} " + " ".join(f"{per[name][k]:>9}" for k in kinds))
print(f"{'total':<12} {sum(total.values()):>7} " + " ".join(f"{sum(p[k] for p in per.values()):>9}" for k in kinds))

def show(r):
    return f"[{r['file'].split(' ')[0]}] {r['math']}\n    fluxion in:  integral({r['fx']},X)\n    fluxion out: {r['out'] or '-'}\n    {r['verdict']}: {r['note']}\n"

gave = [r for r in results if r["verdict"] == "gave up"]
with open(os.path.join(folder, "results.txt"), "w") as fh:
    fh.write("== wrong ==\n")
    fh.writelines(show(r) for r in results if r["verdict"] == "wrong")
    fh.write("\n== unchecked ==\n")
    fh.writelines(show(r) for r in results if r["verdict"] == "unchecked")
    fh.write("\n== unparsed ==\n")
    fh.writelines(show(r) for r in results if r["verdict"] == "unparsed")
    fh.write(f"\n== gave up, first 40 of {len(gave)} ==\n")
    fh.writelines(show(r) for r in gave[:40])
with open(os.path.join(folder, "gaveup-all.txt"), "w") as fh:
    fh.writelines(show(r) for r in gave)
print(f"wrote {folder}/results.txt and gaveup-all.txt")
