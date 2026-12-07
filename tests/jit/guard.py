import subprocess,re,sys
base,head=sys.argv[1],sys.argv[2]
def sh(*a): return subprocess.run(a,capture_output=True,text=True,errors='replace').stdout
def inside_map(text):
    """for each line (1-based) -> True if inside an #ifdef __LIBRETRO__ (or #if defined(__LIBRETRO__)) branch; returns also set of lines of the directives"""
    st=[];res={};dirs=set()
    for i,l in enumerate(text.split('\n'),1):
        s=l.strip()
        if s.startswith('#'):
            d=re.sub(r'^#\s*','',s)
            if re.match(r'(ifdef\s+__LIBRETRO__|ifndef\s+__LIBRETRO__|if\b.*__LIBRETRO__)',d):
                st.append(('ifndef' if d.startswith('ifndef') else 'in')); dirs.add(i); res[i]=True; continue
            if re.match(r'(if|ifdef|ifndef)\b',d): st.append('other'); res[i]=any(x=='in' for x in st[:-1]); continue
            if re.match(r'else\b|elif\b',d):
                if st and st[-1] in('in','ifndef'):
                    st[-1]='ifndef' if st[-1]=='in' else 'in'; dirs.add(i)
                res[i]=any(x=='in' for x in st); continue
            if re.match(r'endif\b',d):
                res[i]=any(x=='in' for x in st)
                if st:
                    if st[-1] in('in','ifndef'): dirs.add(i)
                    st.pop()
                continue
        res[i]=any(x=='in' for x in st)
    return res
files=sh('git','diff','--name-only',base,head).split()
tot=0;bad=[]
for f in files:
    old=sh('git','show',f'{base}:{f}'); new=sh('git','show',f'{head}:{f}')
    if not old or not new: continue   # new or deleted files: nothing existed inside a guard
    mo,mn=inside_map(old),inside_map(new)
    d=sh('git','diff','-U0',base,head,'--',f)
    for m in re.finditer(r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@',d,re.M):
        os_,oc,ns,nc=int(m.group(1)),int(m.group(2) or 1),int(m.group(3)),int(m.group(4) or 1)
        for k in range(oc):
            if mo.get(os_+k): bad.append((f,'old',os_+k))
        for k in range(nc):
            if mn.get(ns+k): bad.append((f,'new',ns+k))
    tot+=1
print('files changed (existing):',tot)
print('lines changed inside __LIBRETRO__ blocks:',len(bad))
for b in bad[:40]: print(b)
