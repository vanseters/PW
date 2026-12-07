import struct
def parse_bsp(d):
    o=0
    def u32():
        nonlocal o; v=struct.unpack_from('<I',d,o)[0]; o+=4; return v
    m=u32(); mats=[]
    for i in range(m):
        r=d[o:o+32]; o+=32
        mats.append(dict(raw=r[:9], name=r[9:].split(b'\0')[0].decode('latin1')))
    nv=u32(); verts=[struct.unpack_from('<15I',d,o+i*60) for i in range(nv)]
    vf=[struct.unpack_from('<15f',d,o+i*60) for i in range(nv)]; o+=nv*60
    nc=u32(); corners=[struct.unpack_from('<iiff',d,o+i*16) for i in range(nc)]; o+=nc*16
    nf=u32(); faces=[struct.unpack_from('<iii',d,o+i*12) for i in range(nf)]; o+=nf*12
    nn=u32(); nodes=[d[o+i*56:o+i*56+56] for i in range(nn)]; o+=nn*56
    nl=u32(); leaves=[struct.unpack_from('<ii',d,o+i*8) for i in range(nl)]; o+=nl*8
    return dict(mats=mats,verts=vf,vraw=verts,corners=corners,faces=faces,nodes=nodes,leaves=leaves,end=o,size=len(d))
