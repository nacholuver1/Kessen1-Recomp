"""usage: k1s_dis.py <elf> <hexstart> <count> [isa=r5900]  -- rabbitizer disassembly (read-only)"""
import sys,struct
sys.path.insert(0,r'D:\Tools\spimdisasm')
import rabbitizer
e=open(sys.argv[1],'rb').read(); a=int(sys.argv[2],16); n=int(sys.argv[3])
po=struct.unpack_from('<I',e,0x1c)[0]; pn=struct.unpack_from('<H',e,0x2c)[0]
segs=[struct.unpack_from('<8I',e,po+i*32) for i in range(pn)]
def rd(v):
    for t,o,va,pa,fs,ms,fl,al in segs:
        if va<=v<va+fs: return struct.unpack_from('<I',e,o+v-va)[0]
for i in range(n):
    v=a+4*i; w=rd(v)
    ins=rabbitizer.Instruction(w,v,category=rabbitizer.InstrCategory.R5900)
    print(f'{v:08x}: {w:08x}  {ins.disassemble()}')
