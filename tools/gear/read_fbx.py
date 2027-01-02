# Minimal reader for binary FBX: meshes with positions, normals, uvs, material index, and node transforms.
import struct, zlib, numpy as np
def _nodes(d, pos, end, wide):
    out=[]
    while pos < end:
        if wide: eo,n,pl=struct.unpack_from('<QQQ',d,pos); q=pos+24
        else: eo,n,pl=struct.unpack_from('<III',d,pos); q=pos+12
        ln=d[q]; name=d[q+1:q+1+ln].decode('latin1'); q+=1+ln
        if eo==0: break
        props=[]; p=q
        for _ in range(n):
            t=chr(d[p]); p+=1
            if t=='Y': props.append(struct.unpack_from('<h',d,p)[0]); p+=2
            elif t=='C': props.append(bool(d[p])); p+=1
            elif t=='I': props.append(struct.unpack_from('<i',d,p)[0]); p+=4
            elif t=='F': props.append(struct.unpack_from('<f',d,p)[0]); p+=4
            elif t=='D': props.append(struct.unpack_from('<d',d,p)[0]); p+=8
            elif t=='L': props.append(struct.unpack_from('<q',d,p)[0]); p+=8
            elif t in 'fdlib':
                cnt,enc,cl=struct.unpack_from('<III',d,p); p+=12
                raw=d[p:p+cl] if enc else d[p:p+cnt*{'f':4,'d':8,'l':8,'i':4,'b':1}[t]]
                p+=len(raw)
                if enc: raw=zlib.decompress(raw)
                props.append(np.frombuffer(raw,{'f':'<f4','d':'<f8','l':'<i8','i':'<i4','b':'u1'}[t],cnt))
            elif t in 'SR':
                l=struct.unpack_from('<I',d,p)[0]; p+=4; props.append(d[p:p+l].decode('latin1') if t=='S' else d[p:p+l]); p+=l
            else: raise ValueError('prop '+t)
        kids=_nodes(d,q+pl,eo,wide) if q+pl<eo else []
        out.append((name,props,kids)); pos=eo
    return out
def parse(path):
    d=open(path,'rb').read()
    if not d.startswith(b'Kaydara FBX Binary'): raise ValueError('not binary fbx')
    v=struct.unpack_from('<I',d,23)[0]
    return _nodes(d,27,len(d)-(200 if v>=7500 else 160),v>=7500)
def kid(n,name):
    for k in n[2]:
        if k[0]==name: return k
def _p70(n):
    r={}
    p=kid(n,'Properties70')
    if p:
        for k in p[2]:
            if k[0]=='P': r[k[1][0]]=k[1][4:]
    return r
def _rot(deg,order=0):
    a=np.radians(deg); c,s=np.cos(a),np.sin(a)
    X=np.array([[1,0,0],[0,c[0],-s[0]],[0,s[0],c[0]]]); Y=np.array([[c[1],0,s[1]],[0,1,0],[-s[1],0,c[1]]]); Z=np.array([[c[2],-s[2],0],[s[2],c[2],0],[0,0,1]])
    return Z@Y@X
def load(path):
    t=parse(path); top={n[0]:n for n in t}
    objs=top['Objects'][2]; con=top['Connections'][2] if 'Connections' in top else []
    gs=_p70(top['GlobalSettings']) if 'GlobalSettings' in top else {}
    geo={}; mod={}; mats={}
    for o in objs:
        if o[0]=='Geometry' and len(o[1])>2 and o[1][2]=='Mesh': geo[o[1][0]]=o
        elif o[0]=='Model': mod[o[1][0]]=o
        elif o[0]=='Material': mats[o[1][0]]=o[1][1].split('\0')[0]
    parent={}; mm={}
    for c in con:
        if c[1][0]=='OO':
            a,b=c[1][1],c[1][2]
            if a in mats: mm.setdefault(b,[]).append(mats[a])
            else: parent.setdefault(a,b)
    def local(m):
        p=_p70(m); T=np.array(p.get('Lcl Translation',[0,0,0]),float); R=np.array(p.get('Lcl Rotation',[0,0,0]),float); S=np.array(p.get('Lcl Scaling',[1,1,1]),float)
        pre=np.array(p.get('PreRotation',[0,0,0]),float)
        M=np.eye(4); M[:3,:3]=_rot(pre)@_rot(R)@np.diag(S); M[:3,3]=T; return M
    def world(i):
        M=np.eye(4)
        while i in mod: M=local(mod[i])@M; i=parent.get(i,0)
        return M
    out=[]
    for gid,g in geo.items():
        V=np.array(kid(g,'Vertices')[1][0],float).reshape(-1,3); I=np.array(kid(g,'PolygonVertexIndex')[1][0])
        mid=parent.get(gid,0); M=world(mid)
        name=mod[mid][1][1].split('\0')[0] if mid in mod else '?'
        ends=np.nonzero(I<0)[0]; idx=np.where(I<0,~I,I)
        def layer(kind,val,ind,w):
            l=kid(g,kind)
            if not l: return None
            a=np.array(kid(l,val)[1][0],float).reshape(-1,w); mp=kid(l,'MappingInformationType')[1][0]; rf=kid(l,'ReferenceInformationType')[1][0]
            if mp=='ByPolygonVertex':
                if rf=='IndexToDirect': a=a[np.array(kid(l,ind)[1][0])]
                return a
            if mp in('ByVertice','ByVertex'):
                if rf=='IndexToDirect': a=a[np.array(kid(l,ind)[1][0])]
                return a[idx]
            return None
        N=layer('LayerElementNormal','Normals','NormalsIndex',3); U=layer('LayerElementUV','UV','UVIndex',2)
        lm=kid(g,'LayerElementMaterial'); pm=np.zeros(len(ends),int)
        if lm:
            a=np.array(kid(lm,'Materials')[1][0]); pm=a if kid(lm,'MappingInformationType')[1][0]=='ByPolygon' else np.full(len(ends),a[0] if len(a) else 0)
        tri=[];tm=[];s=0
        for k,e in enumerate(ends):
            for j in range(s+1,e): tri.append((s,j,j+1)); tm.append(pm[k])
            s=e+1
        tri=np.array(tri); P=(V[idx]@M[:3,:3].T)+M[:3,3]
        if N is not None:
            N=N@np.linalg.inv(M[:3,:3]); N/=np.maximum(np.linalg.norm(N,axis=1,keepdims=True),1e-9)
        if np.linalg.det(M[:3,:3])<0: tri=tri[:,::-1]
        out.append(dict(name=name,pos=P,nor=N,uv=U,tri=tri,mat=np.array(tm),mats=mm.get(mid,[])))
    return out,gs
