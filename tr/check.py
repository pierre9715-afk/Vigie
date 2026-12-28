import re,glob
seen={};n=0
for f in sorted(glob.glob('tr/*.txt')):
    for i,l in enumerate(open(f,encoding='utf8'),1):
        c=l.rstrip('\n').split('|');n+=1
        if c[0] in seen: print("duplicate",f,i,c[0])
        seen[c[0]]=1
        k=c[0].count('{}')
        for j,x in enumerate(c[1:],1):
            m=len(re.findall(r'\{\d?\}',x))
            if m!=k or not x.strip() or x!=x.strip(): print("BAD",f,i,j,repr(x))
print(n,"texts")
