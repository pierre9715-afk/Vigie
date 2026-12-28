import re,collections
names={};P=[];T=[]
for i,l in enumerate(open('tr/know.src',encoding='utf8'),1):
    c=l.rstrip('\n').split('|')
    if len(c)!=16: print("BAD COLUMNS",i,len(c),c[2][:40]);continue
    P.append('|'.join([c[0],c[2],c[1]]));T.append('|'.join(c[2:]))
    for n in c[1].split(','):
        if n in names: print("duplicate",n,i,names[n])
        names[n]=i
for l in open('tr/know_ui.src',encoding='utf8'):
    if l.count('|')!=13: print("BAD",l.count('|'),l[:50])
open('res/prog.txt','w',encoding='utf8').write('\n'.join(P)+'\n')
open('tr/6.txt','w',encoding='utf8').write('\n'.join(T)+'\n'+open('tr/know_ui.src',encoding='utf8').read())
print(len(P),"families",len(names),"programs")
