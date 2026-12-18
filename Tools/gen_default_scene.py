# Rebuild the default Box scene into a larger 4-zone GI test room.
# The FBX layout must stay compatible with Assimp 3.1.1's ASCII parser:
# array continuation lines are unindented, numeric tokens are short, and the
# file is kept small enough to avoid its flaky tokenizer. @SStudio paultang
import re, math, os

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(SCRIPT_DIR, 'Box_Lightmap.base.fbx')
DST = os.path.join(SCRIPT_DIR, '..', 'Content', 'Models', 'Box', 'Box_Lightmap.fbx')
lines = open(SRC, 'r', encoding='latin-1').read().split('\n')

def arr_end(i, ls=None):
    ls = ls or lines; j=i
    while j<len(ls):
        if re.match(r'^\s*}', ls[j]) and j>i: return j
        j+=1
    raise RuntimeError('unterminated')

def get(i):
    j=arr_end(i); s='\n'.join(lines[i:j])
    s=re.sub(r'^\s*[A-Za-z0-9_]+:\s*\*\d+\s*\{\s*a:\s*','',s).strip().rstrip('}').strip()
    return [float(x) for x in s.replace('\n',',').split(',') if x.strip()]

def fmt(v):
    v=float(v)
    return str(int(v)) if v.is_integer() and abs(v)<1e12 else repr(v)

def emit_array(ind, decl, vals, chunk=2000):
    # Assimp 3.1.1 accepts long 'a:' lines only with unindented continuation
    # lines, matching the layout produced by the original Maya FBX export.
    s=','.join(fmt(x) for x in vals)
    chunks=[];cur=''
    for p in s.split(','):
        add=p if not cur else ','+p
        if cur and len(cur)+len(add)>chunk: chunks.append(cur+',');cur=p
        else: cur+=add
    chunks.append(cur)
    return [f'{ind}{decl}: *{len(vals)} {{', ind+'\ta: '+chunks[0]] + chunks[1:] + [ind+'} ']

def block_range(uid):
    s=next(i for i,l in enumerate(lines) if re.match(r'^\tGeometry:\s*'+str(uid)+r'\s*,',l))
    e=s+1
    while e<len(lines) and not re.match(r'^\t[A-Za-z0-9_]+:',lines[e]):e+=1
    return s,e

# ---- 1. scale the room x2 (round to 6 decimals to keep numeric tokens short)
K=2.0
geos=[989569968,989571280,989572592,989573904,989568000,989569312,989574560]
out=[];i=0
while i<len(lines):
    m=re.match(r'^\tGeometry:\s*(\d+),',lines[i])
    if m and int(m.group(1)) in geos:
        out.append(lines[i])  # keep the Geometry header @SStudio paultang
        e=i+1
        while e<len(lines) and not re.match(r'^\t[A-Za-z0-9_]+:',lines[e]): e+=1
        k=next(j for j in range(i,e) if re.match(r'^\s*Vertices:\s*\*',lines[j]))
        vals=[round(x*K,6) for x in get(k)]
        j=arr_end(k)
        out+=emit_array('\t\t','Vertices',vals)
        out+=lines[j+1:e]
        i=e
        continue
    out.append(lines[i]);i+=1
lines=out

# ---- 2. primitives
def chart_rect(idx, cols=5, rows=4):
    u0,u1,v0,v1=.02,.98,.02,.98
    c,r=idx%cols,(idx//cols)%rows
    w,h=(u1-u0)/cols,(v1-v0)/rows
    pad=.006
    return (u0+c*w+pad,v0+r*h+pad,u0+(c+1)*w-pad,v0+(r+1)*h-pad)

def box_geometry(x0,y0,z0,x1,y1,z1):
    faces=[([(x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)],(0,0,1)),
           ([(x1,y0,z0),(x0,y0,z0),(x0,y1,z0),(x1,y1,z0)],(0,0,-1)),
           ([(x1,y0,z1),(x1,y0,z0),(x1,y1,z0),(x1,y1,z1)],(1,0,0)),
           ([(x0,y0,z0),(x0,y0,z1),(x0,y1,z1),(x0,y1,z0)],(-1,0,0)),
           ([(x0,y1,z1),(x1,y1,z1),(x1,y1,z0),(x0,y1,z0)],(0,1,0)),
           ([(x0,y0,z0),(x1,y0,z0),(x1,y0,z1),(x0,y0,z1)],(0,-1,0))]
    V=[];N=[];UV0=[];I=[]
    for f,(vs,n) in enumerate(faces):
        b=f*4
        for v in vs: V+=list(map(float,v))
        for _ in range(4): N+=list(map(float,n))
        UV0+=[0,0,1,0,1,1,0,1]
        I+=[b,b+1,b+2,-(b+3)]
    return V,I,N,UV0

def sphere_geometry(radius,rings=4,segs=6):
    V=[];N=[];UV0=[];I=[]
    for r in range(rings+1):
        phi=math.pi*r/rings
        for s in range(segs):
            th=2*math.pi*s/segs
            x=radius*math.sin(phi)*math.cos(th);y=radius*math.cos(phi);z=radius*math.sin(phi)*math.sin(th)
            V+=[x,y,z];N+=[x/radius,y/radius,z/radius];UV0+=[s/segs,r/rings]
    idx=lambda r,s:r*segs+(s%segs)
    for r in range(rings):
        for s in range(segs):
            a,b,c,d=idx(r,s),idx(r+1,s),idx(r+1,s+1),idx(r,s+1)
            I+=[a,b,c,-(c+1)];I+=[a,c,d,-(d+1)]
    return [round(x,6) for x in V],I,[round(x,6) for x in N],[round(x,6) for x in UV0]

def geom_block(gid,V,I,N,UV0,chart):
    polys=[];cur=[]
    for v in I:
        if v<0: cur.append(-v-1);polys.append(cur);cur=[]
        else: cur.append(v)
    npolyv=sum(len(p) for p in polys)
    Np=[n for p in polys for vi in p for n in N[3*vi:3*vi+3]]
    NW=[1]*npolyv
    UVidx=[vi for p in polys for vi in p]
    xs=V[0::3];zs=V[2::3]
    ex=(max(xs)-min(xs)) or 1;ez=(max(zs)-min(zs)) or 1
    u0,v0,u1,v1=chart
    UV1=[]
    for k in range(len(V)//3):
        UV1+=[round(u0+(V[3*k]-min(xs))/ex*(u1-u0),6),round(v0+(V[3*k+2]-min(zs))/ez*(v1-v0),6)]
    o=[f'\tGeometry: {gid}, "Geometry::", "Mesh" {{']
    o+=emit_array('\t\t','Vertices',V)
    o+=emit_array('\t\t','PolygonVertexIndex',I)
    o+=['\t\tGeometryVersion: 124','\t\tLayerElementNormal: 0 {','\t\t\tVersion: 102','\t\t\tName: ""','\t\t\tMappingInformationType: "ByPolygonVertex"','\t\t\tReferenceInformationType: "Direct"']
    o+=emit_array('\t\t\t','Normals',Np)
    o+=emit_array('\t\t\t','NormalsW',NW)
    o+=['\t\t}']
    for lay,name,uv in [(0,'primary',UV0),(1,'lightMapUV',UV1)]:
        o+=[f'\t\tLayerElementUV: {lay} {{','\t\t\tVersion: 101',f'\t\t\tName: "{name}"','\t\t\tMappingInformationType: "ByPolygonVertex"','\t\t\tReferenceInformationType: "IndexToDirect"']
        o+=emit_array('\t\t\t','UV',uv)
        o+=emit_array('\t\t\t','UVIndex',UVidx)
        o+=['\t\t}']
    o+=['\t\tLayerElementMaterial: 0 {','\t\t\tVersion: 101','\t\t\tName: ""','\t\t\tMappingInformationType: "AllSame"','\t\t\tReferenceInformationType: "IndexToDirect"','\t\t\tMaterials: *1 {','\t\t\t\ta: 0','\t\t\t} ','\t\t}','\t\tLayer: 0 {','\t\t\tVersion: 100','\t\t\tLayerElement:  {','\t\t\t\tType: "LayerElementNormal"','\t\t\t\tTypedIndex: 0','\t\t\t}','\t\t\tLayerElement:  {','\t\t\t\tType: "LayerElementMaterial"','\t\t\t\tTypedIndex: 0','\t\t\t}','\t\t\tLayerElement:  {','\t\t\t\tType: "LayerElementUV"','\t\t\t\tTypedIndex: 0','\t\t\t}','\t\t}','\t\tLayer: 1 {','\t\t\tVersion: 100','\t\t\tLayerElement:  {','\t\t\t\tType: "LayerElementUV"','\t\t\t\tTypedIndex: 1','\t\t\t}','\t\t}','\t}']
    return o

def model_block(mid,name,pos):
    return [f'\tModel: {mid}, "Model::{name}", "Mesh" {{','\t\tVersion: 232','\t\tProperties70:  {','\t\t\tP: "RotationActive", "bool", "", "",1','\t\t\tP: "InheritType", "enum", "", "",1','\t\t\tP: "ScalingMax", "Vector3D", "Vector", "",0,0,0','\t\t\tP: "DefaultAttributeIndex", "int", "Integer", "",0',f'\t\t\tP: "Lcl Translation", "Lcl Translation", "", "A",{pos[0]},{pos[1]},{pos[2]}','\t\t}','\t\tShading: T','\t\tCulling: "CullingOff"','\t}']

# ---- 3. new objects
# Room after scaling: walls at x=z=+/-8..9, floor x,z in [-8,8], y=-1..0, height 12.
# Sun (-0.75,0.977,-0.4) enters via +x/+z sides; the roof over the -x half
# blocks direct sun and sky there, producing the 4 lighting zones.
roof=box_geometry(-9.0,12.0,-9.0,0.0,12.5,9.0)
positions=[(3.2,1.0,3.2),(5.6,1.0,-1.0),(-3.0,1.0,2.0),(-5.5,1.0,4.5),
           (1.5,1.0,-5.0),(-1.5,1.0,-3.0),(-6.0,1.0,-5.5),(6.0,1.0,6.0),
           (0.0,1.0,5.5),(-4.0,1.0,-1.0),(4.5,1.0,4.8),(-6.5,1.0,0.0)]
objs=[('Roof',roof,(0,0,0))]+[(f'SmallSphere{i}',sphere_geometry(1.0),p) for i,p in enumerate(positions)]
gid0,mid0,mat_white=2000000000,3000000000,989568656

# insert geometries before first Model
ins=next(i for i,l in enumerate(lines) if re.match(r'^\tModel:',l))
blk=[]
for k,(name,g,pos) in enumerate(objs): blk+=geom_block(gid0+k,*g,chart_rect(k))
lines[ins:ins]=blk
# insert models before first Material
ins=next(i for i,l in enumerate(lines) if re.match(r'^\tMaterial:',l))
blk=[]
for k,(name,g,pos) in enumerate(objs): blk+=model_block(mid0+k,name,pos)
lines[ins:ins]=blk
# insert connections at the beginning of the Connections block (right after its header)
cs=next(i for i,l in enumerate(lines) if l.startswith('Connections:'))
conns=[]
for k in range(len(objs)):
    gid,mid=gid0+k,mid0+k
    conns+=[f'\tC: "OO",{gid},{mid}',f'\tC: "OO",{mat_white},{mid}',f'\tC: "OO",{mid},0']
lines[cs+1:cs+1]=conns
# bump definitions counts
for i,l in enumerate(lines):
    if re.match(r'^\s*ObjectType: "(Geometry|Model)" \{',l):
        for j in range(i+1,i+6):
            m=re.match(r'^(\s*)Count: (\d+)',lines[j])
            if m: lines[j]=f'{m.group(1)}Count: {int(m.group(2))+len(objs)}';break

open(DST,'w',encoding='latin-1',newline='').write('\n'.join(lines))
print('written',DST,'lines',len(lines),'maxline',max(len(l) for l in lines),'objects',len(objs))
