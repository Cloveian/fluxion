# the key and click tokens uifuzz.py and golden.py draw their random scripts from
import random

toks = ['0','1','2','3','4','5','6','7','8','9','x','y','a','e','+','-','*','/','^','(',')',',','=','.','<','>','!',
        'enter','enter','enter','left','right','up','down','clear','del','2nd','alpha','math','apps','prgm','vars','stat','sin','cos','tan','ln','log',
        'x^2','x^-1','neg','sto','xt','on','menu','trig','esc','doc','cat','template','pi','ee','10^x','e^x','return','ctrl','shift',
        'on+a','on+c','on+x','on+v','on+z','alpha+left','alpha+right','alpha+click:20,150',
        'hover:20,150','hover:160,230','hover:60,60','click:20,150','click:100,100','click:35,172','click:10,230','click:160,230','click:300,220','click:5,5','click:160,120','drag:50,200','drag:200,200']
exprs = ['toint(x,0<=x<=1)', 'tosum(x,0<=x<=1)', 'integral(x,0<=x<=1)', 'limit(x,x=0)', 'riemann(x,0<=x<=1,4,left)', 'apart(1/(x^2-1))', 'divide(x^2+1,x+1)', 'slope((1,2),(3,4))', 'initial(2x,f(1)=3)', 'sum(k,1<=k<=4)', 'solve(x^2-5x+6,x)','integral(x*sin(x),x)','d/dx(x^3*sin(x))','limit(sin(x)/x,x,0)','expand((x+1)^3)','factor(x^2-1)','x^3-3x+1=0','sqrt(x^2-4)/x','(x^2-1)/(x-1)',
         'system(x+y=3,x-y=1)','sum(k,k,1,10)','tangent(x^2,x,1)','critical(x^3-3x,x)','increasing(x^3-3x,x)','implicit(x^2+y^2=25,x,y)','taylor(sin(x),0,5,x)','2x+1<5',
         'solve(x^5-5x+1=0,x)','solve(cos(x)=x,x)','solve(tan(x)=x,x)',
         'sin^2(x)+cos^2(x)','sin^-1(0.5)','x**2','given(f(2)=3,deriv(f,x,2)=1,deriv(f*f,x,2))','x^','^','x^()','sin^2(','sin^(2)(x)^-(x)','ln^-1(x)','^(^(^(^(x','hello world', 'f(x)=x^2+1\nf(3)\nf(a+1)\ng(x)=f(x)+2\ng(f(2))', 'f(x)=f(x)+1', 'f(x)=x\nf(', 'f(x)=x\nf(3', 'f(x)=x\nf()', 'f(x)=x\nff(2)', 'f(e)=e^2\nf(f(3))', '2x^(n+1)\n3','((3)/(8))^(2)y']

# fluxion-desktop spells them key:name, type:text, mouse and wheel
desktop_toks = ['key:f8', 'type:x', 'type:2', 'type:+', 'type:-', 'type:*', 'type:/', 'type:^', 'type:(', 'type:)', 'type:,', 'type:=', 'type:<', 'type:sin(',
                'key:enter', 'key:enter', 'key:bs', 'key:del', 'key:left', 'key:right', 'key:up', 'key:down', 'key:home', 'key:end', 'key:tab', 'key:shift+tab', 'key:ctrl+tab', 'key:esc',
                'key:shift+left', 'key:shift+right', 'key:ctrl+left', 'key:ctrl+right', 'key:ctrl+enter', 'key:shift+enter', 'key:ctrl+bs',
                'key:f1', 'key:f2', 'key:f3', 'key:f4', 'key:f5', 'key:f6', 'key:f7', 'key:ctrl+k', 'key:ctrl+a', 'key:ctrl+c', 'key:ctrl+x', 'key:ctrl+z',
                'key:ctrl+v', 'wheel:1', 'wheel:-1', 'hover:20,150', 'hover:160,230', 'click:20,150', 'click:100,100', 'click:35,172', 'click:10,230',
                'click:160,230', 'click:300,220', 'click:5,5', 'shift+click:20,150', 'drag:50,200', 'drag:200,200',
                # the menu bar, its names along the top and what drops from them
                'key:ctrl+k', 'key:ctrl+k', 'type:so', 'type:e', 'type:edit: ', 'key:ctrl+shift+k', 'click:160,60', 'click:160,40',
                'key:alt+f', 'key:alt+e', 'key:alt+v', 'key:alt+h', 'key:f10', 'key:f10', 'click:22,9', 'click:60,9', 'click:100,9', 'click:150,9',
                'click:200,9', 'click:260,9', 'click:300,9', 'hover:60,9', 'hover:150,9', 'hover:260,9', 'rclick:100,180', 'key:alt+v', 'key:up', 'type:s','rclick:30,150', 'rclick:300,230', 'click:40,30', 'click:40,50', 'click:40,70', 'click:120,40']

# lo to hi tokens, a pasted command (clip: then ctrl+v) with this chance in place of one
def script(lo, hi, paste, desktop=False):
    pool, ctrl_v = (desktop_toks, 'key:ctrl+v') if desktop else (toks, 'on+v')
    keys = []
    for _ in range(random.randint(lo, hi)):
        if random.random() < paste:
            keys += ['clip:' + random.choice(exprs), ctrl_v]
        else:
            keys.append(random.choice(pool))
    return keys
