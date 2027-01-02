# Reader for .blend files: walks the file's own description of its structures.
import struct, zlib, subprocess, numpy as np
def raw(path):
    d=open(path,'rb').read()
    if d[:2]==b'\x1f\x8b': d=zlib.decompress(d,47)
    elif d[:4]==b'\x28\xb5\x2f\xfd': d=subprocess.run(['/home/claude/src/zstd/programs/zstd-decompress','-dc',path],capture_output=True,check=True).stdout
    return d
class Blend:
    def __init__(s,path):
        d=s.d=raw(path)
        assert d[:7]==b'BLENDER',d[:16]
        if d[7:9].isdigit():  # the header used since Blender 5
            hl=int(d[7:9]); s.ps=8; s.ver=int(d[13:17]); p=hl; large=True
        else: s.ps=8 if d[7:8]==b'-' else 4; s.ver=int(d[9:12]); p=12; large=False
        s.blocks=[]; s.by={}
        while p<len(d):
            code=d[p:p+4].rstrip(b'\0').decode('latin1')
            if large: sdna,old,ln,nr=struct.unpack_from('<iQqq',d,p+4); q=p+32
            elif s.ps==8: ln,old,sdna,nr=struct.unpack_from('<iQii',d,p+4); q=p+24
            else: ln,old,sdna,nr=struct.unpack_from('<iIii',d,p+4); q=p+20
            if code=='ENDB': break
            b=(code,old,sdna,nr,q,ln); s.blocks.append(b)
            if old: s.by[old]=b
            if code=='DNA1': s._dna(d[q:q+ln])
            p=q+ln
    def _dna(s,b):
        p=8; n,=struct.unpack_from('<i',b,p); p+=4; names=[]
        for _ in range(n): e=b.index(b'\0',p); names.append(b[p:e].decode('latin1')); p=e+1
        p=(p+3)&~3; p+=4; n,=struct.unpack_from('<i',b,p); p+=4; types=[]
        for _ in range(n): e=b.index(b'\0',p); types.append(b[p:e].decode('latin1')); p=e+1
        p=(p+3)&~3; p+=4; lens=struct.unpack_from('<%dh'%n,b,p); p+=2*n; p=(p+3)&~3; p+=4
        n,=struct.unpack_from('<i',b,p); p+=4; s.structs=[]; s.sid={}
        for _ in range(n):
            t,nf=struct.unpack_from('<hh',b,p); p+=4; off=0; fs={}
            for _ in range(nf):
                ft,fn=struct.unpack_from('<hh',b,p); p+=4; nm=names[fn]; cnt=1; base=nm
                while base.endswith(']'): i=base.rindex('['); cnt*=int(base[i+1:-1]); base=base[:i]
                ptr=base.startswith('*') or base.startswith('(*'); size=(s.ps if ptr else lens[ft])*cnt
                fs[base.lstrip('*').lstrip('(').lstrip('*').split(')')[0]]=(types[ft],off,cnt,ptr,base.count('*')); off+=size
            s.sid[types[t]]=len(s.structs); s.structs.append((types[t],lens[t],fs))
    def at(s,ptr): return s.by.get(ptr)
    def of(s,code): return [S(s,b) for b in s.blocks if b[0]==code]
    def deref(s,ptr,i=0,type=None):
        b=s.by.get(ptr)
        if not b: return None
        return S(s,b,i,type)
F={'float':('f',4),'int':('i',4),'short':('h',2),'char':('b',1),'uchar':('B',1),'ushort':('H',2),'double':('d',8),'int64_t':('q',8),'uint64_t':('Q',8),'int8_t':('b',1),'uint8_t':('B',1),'int16_t':('h',2),'uint32_t':('I',4),'int32_t':('i',4),'uint16_t':('H',2)}
class S:
    def __init__(s,f,b,i=0,type=None,off=None):
        s.f=f; s.b=b; s.t=f.structs[f.sid[type]] if type else f.structs[b[2]]; s.o=b[4]+i*s.t[1] if off is None else off
    def has(s,n): return n in s.t[2]
    def __getitem__(s,n):
        t,o,c,ptr,lv=s.t[2][n]; o+=s.o; d=s.f.d
        if ptr:
            r=struct.unpack_from('<%d%s'%(c,'Q' if s.f.ps==8 else 'I'),d,o); return r[0] if c==1 else r
        if t in F:
            k,w=F[t]
            if t=='char' and c>1: return d[o:o+c].split(b'\0')[0].decode('latin1')
            r=struct.unpack_from('<%d%s'%(c,k),d,o); return r[0] if c==1 else np.array(r)
        return S(s.f,s.b,0,t,o)
    @property
    def name(s): return s['id']['name'][2:]
    def go(s,n,i=0,type=None): return s.f.deref(s[n],i,type)
def lst(f,l,type=None):
    p=l['first']; 
    while p:
        x=f.deref(p,0,type)
        if x is None: break
        yield x
        nx=x['next'] if x.has('next') else x['modifier']['next']; p=nx
def arr(f,ptr,dtype,n,w=1):
    b=f.by.get(ptr)
    if not b: return None
    a=np.frombuffer(f.d,dtype,n*w,b[4]); return a.reshape(-1,w) if w>1 else a
CD={'position':None}
def layers(f,cd,n):
    """name,type -> array of a CustomData."""
    out={}; b=f.by.get(cd['layers'])
    if not b: return out
    for i in range(cd['totlayer']):
        l=S(f,b,i,'CustomDataLayer'); t=l['type']; nm=l['name']; p=l['data']
        if t in(16,): a=arr(f,p,'<f4',n,2+1) if False else None; blk=f.by.get(p); a=None if not blk else np.frombuffer(f.d,np.dtype([('uv','<f4',2),('flag','<i4')]) if blk[5]//n==12 else np.dtype([('uv','<f4',2)]),n,blk[4])['uv']
        elif t==49: a=arr(f,p,'<f4',n,2)
        elif t==48: a=arr(f,p,'<f4',n,3)
        elif t==11: a=arr(f,p,'<i4',n)
        elif t==10: a=arr(f,p,'<f4',n)
        elif t==50: a=arr(f,p,'u1',n)
        else: a=p
        out[(nm,t)]=a
    return out
def store(f,st):
    """Blender 5's attribute storage."""
    out={}
    b=f.by.get(st['dna_attributes'])
    if not b: return out
    for i in range(st['dna_attributes_num']):
        a=S(f,b,i,'Attribute'); nm=a.go('name'); q=f.by.get(a['name']); nm=f.d[q[4]:q[4]+q[5]].split(b'\0')[0].decode() if q else ''
        t=a['data_type']; dom=a['domain']; ar=f.by.get(a['data'])
        if not ar: continue
        A=S(f,ar,0,'AttributeArray') if a['storage_type']==0 else None
        if A is None: continue
        q=f.by.get(A['data']); n=A['size']
        ty={48:('<f4',3),49:('<f4',2),11:('<i4',1),10:('<f4',1),50:('u1',1)}.get(t)
        if q and ty: x=np.frombuffer(f.d,ty[0],n*ty[1],q[4]); out[(nm,dom)]=x.reshape(-1,ty[1]) if ty[1]>1 else x
    return out
def mesh(f,m):
    nv=m['totvert'] if m.has('totvert') else m['verts_num']; np_=m['totpoly'] if m.has('totpoly') else m['faces_num']; nl=m['totloop'] if m.has('totloop') else m['corners_num']
    vd=m['vdata'] if m.has('vdata') else m['vert_data']; ld=m['ldata'] if m.has('ldata') else m['corner_data']; pd=m['pdata'] if m.has('pdata') else m['face_data']
    V=layers(f,vd,nv) if nv else {}; L=layers(f,ld,nl) if nl else {}; P=layers(f,pd,np_) if np_ else {}
    A=store(f,m['attribute_storage']) if m.has('attribute_storage') else {}
    pos=V.get(('position',48)); pos=A.get(('position',0),pos) if pos is None else pos
    if pos is None:
        ptr=m['mvert'] if m.has('mvert') else 0
        if not f.by.get(ptr):
            for (nm,t),a in V.items():
                if t==0: ptr=a
        b=f.by.get(ptr)
        if not b: return None
        sz=f.structs[f.sid['MVert']][1]; pos=np.frombuffer(f.d,np.dtype([('co','<f4',3),('r','V%d'%(sz-12))]),nv,b[4])['co']
    cv=L.get(('.corner_vert',11)); cv=A.get(('.corner_vert',3),cv) if cv is None else cv
    if cv is None:
        ptr=m['mloop'] if m.has('mloop') else 0
        if not f.by.get(ptr):
            for (nm,t),a in L.items():
                if t==26: ptr=a
        cv=arr(f,ptr,'<u4',nl,2)[:,0]
    mat=P.get(('material_index',11)); mat=A.get(('material_index',2),mat) if mat is None else mat
    off=None
    for nm in('poly_offset_indices','face_offset_indices'):
        if m.has(nm) and m[nm]: off=arr(f,m[nm],'<i4',np_+1)
    if off is None:
        ptr=m['mpoly'] if m.has('mpoly') else 0
        if not f.by.get(ptr):
            for (nm,t),a in P.items():
                if t==25: ptr=a
        b=f.by.get(ptr); sz=f.structs[f.sid['MPoly']]; fs=sz[2]; q=np.frombuffer(f.d,np.dtype({'names':['s','n','m'],'formats':['<i4','<i4','<i2'],'offsets':[fs['loopstart'][1],fs['totloop'][1],fs['mat_nr'][1]],'itemsize':sz[1]}),np_,b[4]); off=np.append(q['s'],nl); mat=q['m'] if mat is None else mat
    uv=None
    for (nm,t),a in L.items():
        if t in(16,49) and a is not None and not nm.startswith('.') : uv=a; break
    if uv is None:
        for (nm,dom),a in A.items():
            if dom==3 and a.ndim==2 and a.shape[1]==2: uv=a; break
    return dict(pos=np.array(pos,float),cv=np.array(cv,int),off=np.array(off,int),uv=None if uv is None else np.array(uv,float),mat=np.zeros(np_,int) if mat is None else np.array(mat,int))
MOD={1:'Subsurf',2:'Lattice',3:'Curve',4:'Build',5:'Mirror',6:'Decimate',8:'Armature',10:'Softbody',12:'Array',13:'EdgeSplit',14:'Displace',16:'Smooth',17:'Cast',24:'Bevel',25:'Shrinkwrap',28:'SimpleDeform',29:'Multires',33:'Solidify',34:'Screw',44:'Triangulate',48:'Remesh',53:'Boolean',54:'WeightedNormal',57:'Nodes'}
def objects(f):
    for o in f.of('OB'):
        if o['type']!=1: continue
        loc=o['loc'] if o.has('loc') else None; M=None
        for nm in('obmat','object_to_world'):
            if o.has(nm): M=np.array(o[nm]).reshape(4,4).T
        mods=[]
        for m in lst(f,o['modifiers']):
            md=m['modifier'] if m.has('modifier') else m; mods.append(MOD.get(md['type'],md['type']))
        yield o,M,mods
def packed(f,img):
    """The bytes of a picture stored inside the file."""
    for ip in lst(f,img['packedfiles'],'ImagePackedFile') if img.has('packedfiles') else []:
        pf=ip.go('packedfile',0,'PackedFile')
        if pf:
            b=f.by.get(pf['data']); return f.d[b[4]:b[4]+pf['size']]
    if img.has('packedfile') and img['packedfile']:
        pf=img.go('packedfile',0,'PackedFile'); b=f.by.get(pf['data']); return f.d[b[4]:b[4]+pf['size']]
def tris(m):
    """Fan triangles over corners."""
    off=m['off']; n=np.diff(off); out=[]; mt=[]
    for k in range(2,n.max()+1 if len(n) else 0):
        s=np.nonzero(n>k)[0]
        if len(s): out.append(np.stack([off[s],off[s]+k-1,off[s]+k],1)); mt.append(m['mat'][s])
    return np.concatenate(out),np.concatenate(mt)
