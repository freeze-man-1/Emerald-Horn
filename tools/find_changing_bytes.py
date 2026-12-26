# find_changing_bytes.py DISC-DATA: table entries whose first bytes the original changes itself.
# Such a byte has to be marked in the entry (variable, known). Chance matches are part of the list.
import re,glob,mmap
import sys
d=open(sys.argv[1],'rb').read()
W={0x8d,0x8e,0x8c,0x9c,0xce,0xee,0x0e,0x4e,0x2e,0x6e,0x0c,0x1c}
pat=re.compile(r'\{"([^"]*)",\s*0x([0-9A-Fa-f]{2}),\s*0x([0-9A-Fa-f]{4}),\s*\{((?:0x[0-9A-Fa-f]{2},?\s*){8})\},(.*)')
tot=0;miss=0;seen={}
for f in sorted(glob.glob('src/port/*.hpp')+glob.glob('src/port/*.inc')):
    for l in open(f):
        for m in pat.finditer(l):
            tot+=1; name,bk,pc=m[1],int(m[2],16),int(m[3],16); sig=bytes(int(x,16) for x in re.findall('0x(..)',m[4]))
            tail=re.search(r'(?:true|false)\s*,\s*([\d,\s]+)\}',m[5]); wild={int(x) for x in re.findall(r'\d+',tail[1])} if tail else set()
            p=d.find(sig); 
            if p<0: miss+=1; continue
            pos=[]
            while p>=0 and len(pos)<6: pos.append(p); p=d.find(sig,p+1)
            hit=set()
            for p in pos:
                b=p-(pc&0x1fff)
                if b<0: continue
                page=d[b:b+0x2000]
                key=(b,pc>>13)
                if key not in seen:
                    ws={}
                    for i in range(0x1ffd):
                        if page[i] in W:
                            t=page[i+1]|page[i+2]<<8
                            if t>>13==pc>>13: ws.setdefault(t,[]).append((i|pc&0xe000,page[i]))
                    seen[key]=ws
                for k in range(8):
                    if pc+k in seen[key] and k not in wild: hit.add((k,tuple('%04x:%02x'%x for x in seen[key][pc+k][:3])))
            if hit: print('%-28s %02x:%04x %s %s wild %s %s'%(name,bk,pc,sig.hex(),sorted(hit),sorted(wild),f[9:]))
print(tot,'not on disc as is',miss)
