"""Generate S3 lookup tables from the local embedded model and twiddles."""
import re,struct,sys,zlib
from pathlib import Path
def check(condition,text):
    if not condition:raise ValueError(text)
def emit(path,source):
    if not path.is_file() or path.read_text(encoding='ascii')!=source:
        path.write_text(source,encoding='ascii')
def render(values):
    return '\n'.join('    '+','.join(map(str,values[i:i+8]))+',' for i in range(0,len(values),8))
def generate(model,twiddle,out):
    blob=model.read_bytes()
    check(blob[:4]==b'S66F' and blob[20:24]==b'BI26','Expected S66F/BI26 embedded model')
    check(zlib.crc32(blob[20:])==struct.unpack_from('<I',blob,16)[0],'S66F model checksum mismatch')
    total,extra,depth,pulse=struct.unpack_from('<I3H',blob,20+36)
    check((total,extra,depth,pulse)==(2746,6,5,0),'Incompatible model. Build with LTVOX_MINI_FLASH_LOOKUP=OFF.')
    count=depth*180+126
    start=total-count
    codes=struct.unpack_from('<%dH'%count,blob,20+384+2*start)
    weights=[]
    for v in codes:
        check(0<v<=0x3000,'Unexpected packed weight scale')
        e=v>>10
        x=((v&1023)+1024)<<(e-1) if e else v
        check(0<x<=1<<21 and float(x)==struct.unpack('<e',struct.pack('<H',v))[0]*(1<<24),'Invalid unpacked scale')
        weights.append(x)
    scales='/* Generated from the linked S66F model. */\n'
    scales+='_Static_assert(PACKED_SCALES && S64_SBAND==%d && S64_SCALES==%d,"BI26 lookup layout");\n'%(start,total)
    # Fixed BI26 frame and band layout, checked against generated constants in C.
    check(struct.unpack_from('<I',blob,20+32)[0]==63324,'Unexpected weight count')
    q=struct.unpack_from('<63324b',blob,20+384+2*total)
    def scale(i):
        code=struct.unpack_from('<H',blob,20+384+2*i)[0]
        check(0<code<=0x3000,'invalid packed scale')
        return int(struct.unpack('<e',struct.pack('<H',code))[0]*16777216)
    def emit_table(name,rows,columns):
        return 'static const float %s[%d][%d]={\n'%(name,len(rows),columns)+''.join(
           '    {'+','.join(str(v) for v in row)+'},\n' for row in rows)+'};\n'
    frame=15673
    wband=32156
    sf=741
    filters=[];fc=[]
    def conv(w,sw,width):
        for i in range(width):
            a,b,c,d,e=q[w+5*i:w+5*i+5]
            # Keep the multiply/add order in the runtime scalar product.
            # The reciprocal power of two is exact in binary32, as in the original implementation.
            filters.append((2*a+b,b+2*c+d,d+2*e,scale(sw+i)/33554432,4*q[w+5*width+i]*scale(sw+width+i//8)))
    def output(w,sw,rows):
        for i in range(rows):
            fc.append((scale(sw+i),4*q[w+48*rows+i]*scale(sw+rows+i//8)))
    for i in range(2):
        conv(frame+1416*i,sf+90*i,24)
    for i in range(depth):
        w=wband+5136*i
        sw=start+180*i
        conv(w,sw,48)
        output(w+384,sw+66,48)
        output(w+2736,sw+120,48)
    output(wband+5136*depth,start+180*depth,112)
    check(len(filters)==288 and len(fc)==592,'Unexpected convolution layout')
    scales+='_Static_assert(S64_FRM==15673 && S64_SFRM==741 && S64_BAND==32156 && S64_BOUT==57836 && S64_SBOUT==2620,"BI26 table offsets");\n'
    scales+=emit_table('lt_tap',filters,5)
    scales+=emit_table('lt_fc',fc,2)
    original=twiddle.read_text(encoding='utf-8-sig')
    sine=list(map(int,re.findall(r'-?\d+',original.split('{',1)[1].split('}',1)[0])))
    check(len(sine)==1281,'Unexpected twiddle length')
    q31=[0]*512
    for k in range(2,512,2):
        if k!=256:
            q31[k:k+2]=[2*sine[k],2*sine[k+256]]
    check(all(-(1<<31)<=word<1<<31 for word in q31),'Non-unit Q31 overflow')
    # The 256-point inverse transform indexes these pairs at multiples
    # of four. The second pass starts at the quarter-turn offset.
    indices=set()
    for length in (8,16,32,64,128,256):
        step=1024//length
        for phase in (0,256):
            for j in range(1,length//4):
                k=phase+j*step
                check(k%4==0 and k not in (0,256) and q31[k:k+2]==[sine[k]*2,sine[k+256]*2],'Twiddle indexing mismatch')
                indices.add(k)
    check(len(indices)==126,'Incomplete rotation check')
    tw='/* Generated from twiddle.inc. Entries at 0 and 256 are not used. */\n'
    tw+='static const int32_t lt_q31[512]={\n'+render(q31)+'\n};\n'
    out.mkdir(parents=True,exist_ok=True)
    emit(out/'lt_band_scale.inc',scales)
    emit(out/'lt_q31.inc',tw)
if __name__=='__main__':generate(*(Path(arg) for arg in sys.argv[1:]))
