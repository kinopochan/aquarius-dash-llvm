#!/usr/bin/env python3
"""gen.py seed dir: a random C program without undefined behaviour, in two files that call each other."""
import random,sys,os
seed=int(sys.argv[1]); d=sys.argv[2]; r=random.Random(seed); os.makedirs(d,exist_ok=True)
I=['u8','s8','u16','s16','u32','s32','u64','s64']; FL=seed%2==0
structs=[]; H=['#include "rt.h"','#define NI __attribute__((noinline))',
'static inline s32 sdiv(s32 a,s32 b){return b==0||b==-1?a^b:a/b;} static inline s32 smod(s32 a,s32 b){return b==0||b==-1?a:a%b;}',
'static inline u32 udiv(u32 a,u32 b){return b?a/b:a;} static inline u32 umod(u32 a,u32 b){return b?a%b:b;}',
'static inline u32 fb(float f){union{float f;u32 u;}v;v.f=f;return f!=f?0x7fc00000u:v.u;}',
'static inline s32 f2i(float x){return x>-1e9f&&x<1e9f?(s32)x:7;}']
for i in range(r.randint(2,5)):
    n=r.choice([1,1,2,2,3,4,5]); f=[]
    for j in range(n):
        t=r.choice(I+['u8','u16','u32']+(['float'] if FL else [])); a=r.choice([0,0,0,2,3,4]) if r.random()<.4 else 0
        f.append((t,f'f{j}',a))
    structs.append(f); H.append(f'struct S{i}{{'+''.join(f'{t} {n}{"[%d]"%a if a else ""};' for t,n,a in f)+'};')
G=[]
for i in range(r.randint(4,9)):
    t=r.choice(I); n=r.choice([0,0,8,16,64]); G.append((t,f'g{i}',n))
def rt(): 
    x=r.random()
    if x<.25: return 'struct S%d'%r.randrange(len(structs))
    if FL and x<.4: return 'float'
    return r.choice(I+['s32','u32'])
F=[]
for i in range(r.randint(5,9)):
    F.append((i,rt() if r.random()<.92 else 'void',[rt() for _ in range(r.choice([0,1,1,2,2,3,4,5,6,8]))]))
def proto(f): return f'{f[1]} fn{f[0]}('+(', '.join(f'{t} p{i}' for i,t in enumerate(f[2])) or 'void')+')'
class Ctx:
    def __init__(s,f): s.f=f; s.v=[(t,f'p{i}') for i,t in enumerate(f[2])] if f else []; s.n=0; s.loop=0; s.calls=0; s.ro=set()
def const():
    return r.choice([str(r.randint(0,10)),str(r.randint(0,300)),hex(r.getrandbits(32))+'u','0x7fffffff','0x80000000u','0xffffffffu','0xffu','0xffffu','1','255','(-1)',f'({-r.randint(1,200)})'])
def leaf(c,fl=False):
    o=[]
    for t,n in c.v:
        if t.startswith('struct'):
            for ft,fn,a in structs[int(t[8:])]:
                o.append((ft,f'{n}.{fn}'+(f'[{r.randrange(a)}]' if a else '')))
        else: o.append((t,n))
    if not fl:
        for t,n,a in G: o.append((t,n if not a else f'{n}[({idx(c)})&{a-1}]'))
    o=[e for t,e in o if (t=='float')==fl]
    return r.choice(o) if o else ('1.5f' if fl else const())
def idx(c):
    x=[n for t,n in c.v if t in I]; return f'(u32){r.choice(x)}+{r.randrange(9)}' if x else str(r.randrange(8))
def fe(c,k):
    if k<=0 or r.random()<.2: return leaf(c,True) if r.random()<.8 else r.choice(['1.5f','(-3.25f)','0.1f','1e10f','0.0f'])
    x=r.random()
    if x<.6: return f'({fe(c,k-1)}{r.choice("+-**/")}{fe(c,k-1)})'
    if x<.7: return f'(- {fe(c,k-1)})'
    if x<.9: return f'(float)({r.choice(["s32","u32","s16","u8"])})({e(c,k-1)})'
    return f'({fe(c,k-1)}{r.choice(["<","<=",">",">=","==","!="])}{fe(c,k-1)}?{fe(c,k-1)}:{fe(c,k-1)})'
def call(c,ty=None):
    fs=[f for f in F if c.f and f[0]<c.f[0] and (ty is None or f[1]==ty)] if c.f else F
    if not fs or c.calls>=3 or c.loop: return None
    f=r.choice(fs); c.calls+=1; a=[]
    for t in f[2]:
        if t.startswith('struct'):
            x=[n for tt,n in c.v if tt==t]; a.append(r.choice(x) if x else f'(({t}){{0}})')
        elif t=='float': a.append(fe(c,1))
        else: a.append(e(c,1))
    return f,f'fn{f[0]}({", ".join(a)})'
def e(c,k):
    if k<=0 or r.random()<.12: return leaf(c) if r.random()<.75 else const()
    x=r.random(); T=r.choice(['u32','u32','u32','u64','s32']); U='u64' if T=='u64' else 'u32'
    a=lambda:e(c,k-1)
    if x<.33: return f'(({T})(({U})({a()}){r.choice("+-*&|^")}({U})({a()})))'
    if x<.45:
        m=63 if T=='u64' else 31; n=str(r.randrange(m+1)) if r.random()<.6 else f'(({a()})&{m})'
        if r.random()<.4: return f'((({"s64" if m==63 else "s32"})({a()}))>>{n})'
        return f'((({U})({a()})){r.choice(["<<",">>"])}{n})'
    if x<.52:
        v=leaf(c); n=r.randrange(1,32) if r.random()<.6 else None
        if n: return f'(((u32){v}<<{n})|((u32){v}>>{32-n}))'
        w=leaf(c); return f'(((u32){v}<<((u32){w}&31))|((u32){v}>>(-(u32){w}&31)))'
    if x<.62: 
        b=a() if r.random()<.5 else str(r.choice([2,3,5,7,10,16,60,100,1000,-3,-8]))
        return f'{r.choice(["sdiv","smod","udiv","umod"])}({a()},{b})'
    if x<.76: return f'(({r.choice(["s32","u32","s64","u64","u8","s16"])})({a()}){r.choice(["<","<=",">",">=","==","!="])}({r.choice(["s32","u32","s64","u8"])})({a()}))'
    if x<.84: return f'(({a()})?({a()}):({a()}))'
    if x<.92: return f'(({r.choice(I)})({a()}))'
    if x<.95: return f'({r.choice(["~","-"])}({U})({a()}))'
    if FL and x<.98: return f'f2i({fe(c,k-1)})'
    return f'({a()}{r.choice(["&&","||"])}{a()})'
def lv(c):
    o=[]
    for t,n in c.v:
        if n in c.ro: continue
        if t.startswith('struct'):
            for ft,fn,a in structs[int(t[8:])]: o.append((ft,f'{n}.{fn}'+(f'[({idx(c)})%{a}]' if a else '')))
        else: o.append((t,n))
    for t,n,a in G: o.append((t,n if not a else f'{n}[({idx(c)})&{a-1}]'))
    return r.choice(o)
def st(c,k,ind):
    p='  '*ind; x=r.random()
    if x<.45 or k<=0:
        t,n=lv(c)
        if t=='float': return f'{p}{n} = {fe(c,2)};\n'
        if r.random()<.35: return f'{p}{n} {r.choice(["+=","-=","^=","|=","&=" ])} {e(c,2)};\n' if t[0]=='u' and t not in('u8','u16') else f'{p}{n} = ({t})((u32){n}+(u32)({e(c,2)}));\n'
        return f'{p}{n} = {e(c,3)};\n'
    if x<.6:
        c.n+=1; t=rt(); n=f'v{c.n}'; s=len(c.v)
        if t.startswith('struct'):
            q=call(c,t); i=q[1] if q else next((m for tt,m in c.v if tt==t),None) or f'({t}){{0}}'
        else: i=fe(c,2) if t=='float' else e(c,3)
        c.v.append((t,n)); return f'{p}{t} {n} = {i};\n'
    if x<.76:
        s=len(c.v); b=block(c,k-1,ind+1); c.v=c.v[:s]; q=''
        if r.random()<.5: q=f'{p}else {{\n{block(c,k-1,ind+1)}{p}}}\n'; c.v=c.v[:s]
        return f'{p}if ({e(c,2)}) {{\n{b}{p}}}\n{q}'
    if x<.88 and c.loop<2:
        c.n+=1; i=f'i{c.n}'; s=len(c.v); c.v.append(('s32',i)); c.ro.add(i); c.loop+=1; b=block(c,k-1,ind+1); c.loop-=1; c.v=c.v[:s]
        n=r.choice([3,8,17]); h=r.choice([f's32 {i} = 0; {i} < {n}; {i}++',f's32 {i} = {n}; {i} > 0; {i}--',f's32 {i} = {n}; {i}--; '])
        br=f'{p}  if ({e(c,1)}) {r.choice(["break","continue"])};\n' if r.random()<.3 else ''
        return f'{p}for ({h}) {{\n{b}{br}{p}}}\n'
    if x<.94:
        o=f'{p}switch ((u32)({e(c,1)}) % {r.choice([5,9,12])}) {{\n'
        for q in r.sample(range(12),r.randint(3,9)):
            s=len(c.v); o+=f'{p}case {q}: {{\n{block(c,0,ind+1)}{p}}} {r.choice(["break;","break;",""])}\n'; c.v=c.v[:s]
        return o+f'{p}default:;\n{p}}}\n'
    q=call(c)
    if not q: return st(c,0,ind)
    f,s=q
    if f[1] in I: t,n=G[0][0],'g0' if not G[0][2] else 'g0[1]'; return f'{p}{n} ^= {s};\n'
    return f'{p}{s};\n'
def block(c,k,ind): return ''.join(st(c,k,ind) for _ in range(r.randint(1,4)))
def fn(f):
    c=Ctx(f); b=''.join(st(c,3,1) for _ in range(r.randint(2,8))); t=f[1]
    if t=='void': q=''
    elif t.startswith('struct'):
        x=[n for tt,n in c.v if tt==t]; q=f'  return {r.choice(x)};\n' if x else f'  return ({t}){{{", ".join("{"+(fe(c,1) if ft=="float" else f"({ft})("+e(c,1)+")")+"}" if a else (fe(c,1) if ft=="float" else f"({ft})("+e(c,1)+")") for ft,_,a in structs[int(t[8:])])}}};\n'
    else: q=f'  return {fe(c,2) if t=="float" else e(c,2)};\n'
    return f'NI {proto(f)} {{\n{b}{q}}}\n'
for t,n,a in G: H.append(f'extern {t} {n}{f"[{a}]" if a else ""};')
H+= [proto(f)+';' for f in F]
for i,s in enumerate(structs):
    H.append(f'static inline u32 h{i}(struct S{i} s){{u32 h=0;'+''.join((f'for(int i=0;i<{a};i++)' if a else '')+f'h=h*31+'+(f'fb(s.{n}{"[i]" if a else ""})' if t=='float' else f'(u32)s.{n}{"[i]" if a else ""}')+(f'+(u32)((u64)s.{n}{"[i]" if a else ""}>>32)' if t in('u64','s64') else '')+';' for t,n,a in s)+'return h;}')
open(d+'/p.h','w').write('\n'.join(H)+'\n')
A='#include "p.h"\n'+'\n'.join(f'{t} {n}{f"[{a}]" if a else ""} = {"{"+",".join(str(r.randint(0,120)) for _ in range(a))+"}" if a else r.randint(0,120)};' for t,n,a in G)+'\n'; B='#include "p.h"\n'
for f in F:
    if f[0]%2: B+=fn(f)
    else: A+=fn(f)
B+="static u32 seed; static u32 rnd(void) { seed = seed * 1103515245u + 12345u; return seed ^ seed >> 13; }\n#define RND rnd()\n"
B+='void test(void) {\n  seed = 1;\n'
for f in F:
    B+=f'  {{ u32 s = 0;\n    for (int i = 0; i < 12; i++) {{\n'; a=[]
    for i,t in enumerate(f[2]):
        if t.startswith('struct'):
            B+=f'      {t} a{i};\n'
            for ft,fnm,n in structs[int(t[8:])]:
                v='(float)(s32)RND * 0.001f' if ft=='float' else 'RND'
                B+=f'      '+(f'for (int j = 0; j < {n}; j++) ' if n else '')+f'a{i}.{fnm}{"[j]" if n else ""} = {v};\n'
        else: B+=f'      {t} a{i} = '+('(float)(s32)RND * 0.001f' if t=='float' else r.choice(['RND','RND','RND % 20','RND >> 24','(u64)RND * 0x12345677u' ]))+';\n'
        a.append(f'a{i}')
    q=f'fn{f[0]}({", ".join(a)})'
    if f[1]=='void': B+=f'      {q};\n'
    elif f[1]=='float': B+=f'      s = s * 31 + fb({q});\n'
    elif f[1].startswith('struct'): B+=f'      s = s * 31 + h{f[1][8:]}({q});\n'
    else: B+=f'      {{ {f[1]} x = {q}; s = s * 31 + (u32)x + (u32)((u64)x >> 32); }}\n'
    B+='    }\n'+f'    rt_kv("fn{f[0]}", s); }}\n'
for t,n,a in G:
    B+=(f'  {{ u32 s = 0; for (int i = 0; i < {a}; i++) s = s * 31 + (u32){n}[i]; rt_kv("{n}", s); }}\n' if a else f'  rt_kv("{n}", (u32){n});\n')
B+='}\n'
open(d+'/a.c','w').write(A); open(d+'/b.c','w').write(B)
