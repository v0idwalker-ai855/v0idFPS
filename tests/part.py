import os,re,sys
# every top-level def/helper of run.py, then the chosen blocks
s=open(os.path.dirname(os.path.abspath(__file__))+'/run.py').read(); L=s.split('\n')
def at(p): return next(k for k,x in enumerate(L) if x.startswith(p))
i=at('# a game that can freeze above 30: keeps'); a=at(sys.argv[1]); b=at(sys.argv[2]) if sys.argv[2]!='END' else len(L)
head='\n'.join(L[:i]); mid=L[i:a]; out=[]; k=0
while k<len(mid):
    if re.match(r'(def|class) ',mid[k]):
        out.append(mid[k]); k+=1
        while k<len(mid) and (mid[k].startswith((' ','\t'))): out.append(mid[k]); k+=1
    elif re.match(r'(import|from) ',mid[k]): out.append(mid[k]); k+=1
    else: k+=1
exec(compile(head+'\n'+'\n'.join(out)+'\n'+'''import urllib.error
c = Con(games=[('PPSA10001', 'J', '01.000.000')]); g = Game(c, 'PPSA10001', 'ue'); base_text = g.first['text']; g.close(); c.stop()
P = lambda: [int(x) for x in g.ask('p').split()]
ALL = lambda: open(c.root + '/log').read(); L = lambda: open(c.root + '/log').read()[-4000:]; TV = lambda: c.state()['hztv']; J = lambda t: {k: c.game(t)[k] for k in ('hz', 'hzo', 'hzl', 'hzw', 'hza', 'fps', 'live')}\n'''+'\n'.join(L[a:b])+'\nprint("bad",bad)\n',os.path.dirname(os.path.abspath(__file__))+'/run.py','exec'),{'__name__':'__main__','__file__':os.path.dirname(os.path.abspath(__file__))+'/run.py'})
