# Reader for glTF/GLB: every mesh primitive in world space, with its material's picture names.
import json, struct, base64, os, numpy as np
CT={5120:'<i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}; NC={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}
def load(path):
    d=open(path,'rb').read(); bins=[]
    if d[:4]==b'glTF':
        p=12; j=None
        while p<len(d):
            l,t=struct.unpack_from('<II',d,p); c=d[p+8:p+8+l]; p+=8+l
            if t==0x4E4F534A: j=json.loads(c)
            else: bins.append(c)
    else: j=json.loads(d)
    buf=[]
    for i,b in enumerate(j['buffers']):
        u=b.get('uri')
        buf.append(bins[0] if u is None else base64.b64decode(u.split(',',1)[1]) if u.startswith('data:') else open(os.path.join(os.path.dirname(path),u),'rb').read())
    def acc(i):
        a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]; n=NC[a['type']]; dt=np.dtype(CT[a['componentType']]); o=v.get('byteOffset',0)+a.get('byteOffset',0); st=v.get('byteStride',0) or dt.itemsize*n
        if st==dt.itemsize*n: x=np.frombuffer(buf[v['buffer']],dt,a['count']*n,o).reshape(-1,n)
        else: x=np.stack([np.frombuffer(buf[v['buffer']],dt,n,o+k*st) for k in range(a['count'])])
        return x.astype(float)/np.iinfo(dt).max if a.get('normalized') else x
    def local(n):
        if 'matrix' in n: return np.array(n['matrix'],float).reshape(4,4).T
        M=np.eye(4); x,y,z,w=n.get('rotation',[0,0,0,1]); R=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
        M[:3,:3]=R@np.diag(n.get('scale',[1,1,1])); M[:3,3]=n.get('translation',[0,0,0]); return M
    out=[]
    def walk(i,M):
        n=j['nodes'][i]; M=M@local(n)
        if 'mesh' in n:
            for p in j['meshes'][n['mesh']]['primitives']:
                P=np.array(acc(p['attributes']['POSITION']),float)@M[:3,:3].T+M[:3,3]; N=np.array(acc(p['attributes']['NORMAL']),float)@np.linalg.inv(M[:3,:3]) if 'NORMAL' in p['attributes'] else None
                if N is not None: N/=np.maximum(np.linalg.norm(N,axis=1,keepdims=True),1e-9)
                U=np.array(acc(p['attributes']['TEXCOORD_0']),float) if 'TEXCOORD_0' in p['attributes'] else np.zeros((len(P),2)); U=np.stack([U[:,0],1-U[:,1]],1)
                T=acc(p['indices']).reshape(-1,3).astype(int) if 'indices' in p else np.arange(len(P)).reshape(-1,3)
                if np.linalg.det(M[:3,:3])<0: T=T[:,::-1]
                out.append(dict(name=n.get('name',''),pos=P,nor=N,uv=U,tri=T,mat=j['materials'][p['material']] if 'material' in p else {}))
        for c in n.get('children',[]): walk(c,M)
    for r in j['scenes'][j.get('scene',0)]['nodes']: walk(r,np.eye(4))
    def image(ref):
        t=j['textures'][ref['index']]; im=j['images'][t['source']]
        if 'uri' in im:
            return base64.b64decode(im['uri'].split(',',1)[1]) if im['uri'].startswith('data:') else os.path.join(os.path.dirname(path),im['uri'])
        v=j['bufferViews'][im['bufferView']]; return buf[v['buffer']][v.get('byteOffset',0):v.get('byteOffset',0)+v['byteLength']]
    return out,image,j
