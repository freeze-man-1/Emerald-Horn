import sys, os; sys.path.insert(0, os.environ.get('PCENGINERECOMP', '../pcenginerecomp'))
from pcerecomp import isa
R=[r.split('.') for r in isa._ROWS]
def ins(d,pc):
    """d: bytes at pc -> (len,text)"""
    m,md=R[d[0]]; n=isa._LENGTH[md]; b=d[:n]; w=lambda i:b[i]|b[i+1]<<8
    rel=lambda o:(pc+n+(o if o<128 else o-256))&0xffff
    f={'imm':lambda:'#$%02x'%b[1],'zpg':lambda:'$%02x'%b[1],'zpx':lambda:'$%02x,x'%b[1],'zpy':lambda:'$%02x,y'%b[1],'idx':lambda:'($%02x,x)'%b[1],'idy':lambda:'($%02x),y'%b[1],'zpi':lambda:'($%02x)'%b[1],
     'rel':lambda:'$%04x'%rel(b[1]),'abs':lambda:'$%04x'%w(1),'abx':lambda:'$%04x,x'%w(1),'aby':lambda:'$%04x,y'%w(1),'ind':lambda:'($%04x)'%w(1),'iax':lambda:'($%04x,x)'%w(1),
     'zrl':lambda:'$%02x,$%04x'%(b[1],rel(b[2])),'imz':lambda:'#$%02x,$%02x'%(b[1],b[2]),'izx':lambda:'#$%02x,$%02x,x'%(b[1],b[2]),'ima':lambda:'#$%02x,$%04x'%(b[1],w(2)),'imx':lambda:'#$%02x,$%04x,x'%(b[1],w(2)),
     'blk':lambda:'$%04x,$%04x,#$%04x'%(w(1),w(3),w(5))}.get(md,lambda:'')()
    return n,(m+' '+f).strip()
