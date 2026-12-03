src=open('sim.py').read().split('cases={')[0]
# jitter: the burst GPU time varies picture to picture (an LCG, +-10 ms)
src=src.replace("ready[made%8]=max(prev,rRE)+g","jit=((made*1103515245+12345)>>8)%21-10 if burst else 0\n            ready[made%8]=max(prev,rRE)+g+jit*MS")
ns={}; exec(src,ns)
ns2={}; exec(src.replace("pE=est(pE,rPres)","pE=rPres"),ns2)
MS=ns['MS']
for c,gg in (('j20',20),('j26',26),('j30',30)):
    L=(5*MS,MS//10,4*MS,5*MS,3*MS,gg*MS,120,240,1,MS//2)
    for name,n,m in (('plan',ns,1),('est',ns,2),('last',ns2,2)):
        R=n['run'](600,L,m); print(c,name,{k:R[k] for k in ('presents','shown','held','over','behind','rw','sw','blocked')}, 'sw',round(R['swns']/1e6,1),'rw', round(R['rwns']/1e6,1),'late', round(R['late']/1e6,2))
