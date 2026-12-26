import struct,sys
class BSA:
    def __init__(s,p):
        s.f=open(p,'rb'); v,ho,n=struct.unpack('<III',s.f.read(12)); fs=[struct.unpack('<II',s.f.read(8)) for _ in range(n)]
        no=struct.unpack('<%dI'%n,s.f.read(4*n)); names=s.f.read(ho-12*n); s.base=12+ho+8*n
        s.d={names[o:names.index(b'\0',o)].decode('latin1').lower():z for o,z in zip(no,fs)}
    def get(s,n): z,o=s.d[n.lower()]; s.f.seek(s.base+o); return s.f.read(z)
