#!/usr/bin/env python3
"""Generate the editable ThunderDrome circuit mesh pack."""
import gzip, json, math, struct
from pathlib import Path
here=Path(__file__).parent
rows=[]; blob=bytearray(); materials=[]
def colour(hex):
    c=[int(hex[i:i+2],16)/255 for i in (0,2,4)]
    return [x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in c]
def material(name,c,rough=.65,metal=.1):
    materials.append(dict(name=name,colour=colour(c),roughness=rough,metalness=metal)); return len(materials)-1
asphalt=material('Track asphalt','273136',.95,0); ground=material('Infield','344c41',.95,0); concrete=material('Concrete','778482',.85,0); wall=material('Barrier charcoal','202a2d',.8,0); white=material('Track white','e8e3d3',.8,0); red=material('Signal orange','ef5b32',.65,0); gold=material('Thunder amber','ffc448',.5,.05); steel=material('Brushed metal','758382',.5,.5); seats=material('Stand seats','29484a',.75,0); black=material('Starting grid black','12191b',.85,0); neon=material('Electric turquoise','55daba',.5,.1)
def group(id,name,desc): rows.append(dict(id=id,name=name,description=desc,kind='group',parent=None))
class Mesh:
    def __init__(self): self.tris=[]
    def tri(self,a,b,c,mat):
        u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]; n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]; length=math.sqrt(sum(x*x for x in n)) or 1;n=[x/length for x in n]
        self.tris.append((a,b,c,n,mat))
    def quad(self,a,b,c,d,m): self.tri(a,b,c,m);self.tri(a,c,d,m)
    def box(self,x,y,z,w,h,d,m):
        x0,x1=x-w/2,x+w/2;y0,y1=y-h/2,y+h/2;z0,z1=z-d/2,z+d/2
        self.quad((x0,y1,z0),(x0,y1,z1),(x1,y1,z1),(x1,y1,z0),m)
        self.quad((x0,y0,z1),(x0,y0,z0),(x1,y0,z0),(x1,y0,z1),m)
        self.quad((x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1),m)
        self.quad((x1,y0,z0),(x0,y0,z0),(x0,y1,z0),(x1,y1,z0),m)
        self.quad((x1,y0,z1),(x1,y0,z0),(x1,y1,z0),(x1,y1,z1),m)
        self.quad((x0,y0,z0),(x0,y0,z1),(x0,y1,z1),(x0,y1,z0),m)
    def ring(self,x,z,r1,r2,y,mat,segments=64):
        for i in range(segments):
            a=2*math.pi*i/segments;b=2*math.pi*(i+1)/segments
            self.quad((x+r1*math.cos(a),y,z+r1*math.sin(a)),(x+r1*math.cos(b),y,z+r1*math.sin(b)),(x+r2*math.cos(b),y,z+r2*math.sin(b)),(x+r2*math.cos(a),y,z+r2*math.sin(a)),mat)
    def cylinder(self,x,z,r0,r1,y0,y1,mat,segments=24):
        for i in range(segments):
            a=2*math.pi*i/segments;b=2*math.pi*(i+1)/segments
            p=lambda r,y,t:(x+r*math.cos(t),y,z+r*math.sin(t))
            self.quad(p(r0,y0,b),p(r0,y0,a),p(r1,y1,a),p(r1,y1,b),mat)
            self.tri((x,y1,z),p(r1,y1,b),p(r1,y1,a),mat)
    def ramp(self,x,z,w,d,h,mat):
        a=(x-w/2,.08,z+d/2);b=(x+w/2,.08,z+d/2);c=(x+w/2,h,z-d/2);d0=(x-w/2,h,z-d/2);self.quad(a,b,c,d0,mat)
        self.quad((x-w/2,.08,z-d/2),d0,c,(x+w/2,.08,z-d/2),mat)
        self.tri(a,d0,(x-w/2,.08,z-d/2),mat);self.tri(b,(x+w/2,.08,z-d/2),c,mat)
    def save(self,id,name,desc,parent,position=(0,0,0),collision=True):
        offset=len(blob)
        for a,b,c,n,slot in self.tris:
            for p in (a,b,c): blob.extend(struct.pack('<8f',*p,*n,p[0]*.2,p[2]*.2))
            blob.extend(struct.pack('<I',slot))
        rows.append(dict(id=id,name=name,description=desc,kind='surface',parent=parent,position=list(position),offset=offset,triangles=len(self.tris),materialSlot=self.tris[0][-1],shadows=True,collision=collision))

# Stadium-shaped circuit: 120 m straights connected by 30–50 m radius turns.
# Banking ramps smoothly up through each turn, with zero bank on the straights.
def course(r):
    pts=[]
    for i in range(41):
        z=-60+120*i/40; pts.append((r,0,z))
    for i in range(1,65):
        a=math.pi*i/64; pts.append((r*math.cos(a),(r-30)*.11*math.sin(a)**2,60+r*math.sin(a)))
    for i in range(1,41):
        z=60-120*i/40; pts.append((-r,0,z))
    for i in range(1,65):
        a=math.pi+math.pi*i/64; pts.append((r*math.cos(a),(r-30)*.11*math.sin(a)**2,-60+r*math.sin(a)))
    return pts

def ribbon(m,r1,r2,mat,offset=0):
    a,b=course(r1),course(r2)
    for i in range(len(a)-1):
        p=lambda t:(t[0],t[1]+offset,t[2])
        m.quad(p(a[i]),p(a[i+1]),p(b[i+1]),p(b[i]),mat)

group('thunder-foundation','Circuit & infield','Banked oval circuit, shoulders and infield.')
m=Mesh();m.box(0,-.65,0,160,1.0,270,ground);m.save('thunder-ground','ThunderDrome · Infield','Broad ground and run-off around the circuit.','thunder-foundation')
m=Mesh()
for i in range(10):ribbon(m,30+i*2,32+i*2,asphalt)
m.save('thunder-track','ThunderDrome · Banked Circuit','A 20 m wide oval with 120 m straights and progressively banked turns.','thunder-foundation')
m=Mesh();ribbon(m,27,30,concrete,-.015);ribbon(m,50,53,concrete,-.015)
m.save('thunder-shoulders','Concrete Shoulders','Concrete shoulders beside the circuit.','thunder-foundation')
m=Mesh();ribbon(m,30.12,30.35,white,.018);ribbon(m,49.65,49.88,white,.018)
# Alternating curb blocks around the turns and straights.
for side in (30.4,48.9):
    inner,outer=course(side),course(side+.7)
    for i in range(len(inner)-1):
        if i%2:continue
        p=lambda q:(q[0],q[1]+.024,q[2])
        m.quad(p(inner[i]),p(inner[i+1]),p(outer[i+1]),p(outer[i]),red)
# Grid boxes and a checkered start line on the west straight (drives +Z).
for col in range(18):
    for row in range(2): m.box(-49.0+col, .026, -20+row, .96,.015,.96,white if (col+row)%2==0 else black)
for z in (-45,-37,-29):
    for x in (-46,-39,-32):
        m.box(x,.024,z,3.4,.015,.12,white);m.box(x-1.7,.024,z+1,.12,.015,2,white);m.box(x+1.7,.024,z+1,.12,.015,2,white)
m.save('thunder-markings','Kerbs & Starting Grid','Circuit edge lines, kerbs and the checkered start/finish stripe.','thunder-foundation',collision=False)

group('thunder-safety','Safety barriers','Continuous outer and inner barriers enclosing the circuit.')
def barrier(r,name,id):
    m=Mesh(); path=course(r)
    for a,b in zip(path,path[1:]):
        m.quad((a[0],a[1]-.02,a[2]),(b[0],b[1]-.02,b[2]),(b[0],b[1]+1.25,b[2]),(a[0],a[1]+1.25,a[2]),wall)
    m.save(id,name,'Continuous physical collision wall.','thunder-safety')
barrier(53,'Outer Safety Wall','thunder-wall-outer');barrier(27,'Inner Safety Wall','thunder-wall-inner')
m=Mesh()
for r in (26.96,52.96):ribbon(m,r,r+.08,gold,1.27)
m.save('thunder-wall-trim','Safety Wall Trim','Amber highlights along both safety walls.','thunder-safety',collision=False)

group('thunder-stadium','Stadium architecture','Start gantry, spectator stands, lighting towers and race control.')
m=Mesh()
for x in (-52.5,-27.5):
    m.box(x,2.9,-20,.55,5.8,.75,steel);m.box(x,.4,-20,1.4,.8,1.8,wall)
m.box(-40,5.8,-20,25.7,.8,.75,wall);m.box(-40,5.34,-19.6,24.5,.12,.08,gold)
for x in (-43,-41.5,-40,-38.5,-37):m.box(x,5.2,-19.58,.8,.24,.08,red)
m.save('thunder-gantry','Start / Finish Gantry','A physical starting gantry above the west straight.','thunder-stadium')
# Long terraced grandstands outside the straights; individual seats are stripes.
m=Mesh()
for side in (-1,1):
    for tier in range(6):
        x=side*(59+tier*2.2);y=.45+tier*.65
        m.box(x,y,0,2.2,.9,106,concrete)
        m.box(x,y+.48,0,1.6,.1,104,seats)
        for z in range(-50,51,5):m.box(x,y+.58,z,1.4,.09,.12,gold if (z//5+tier)%7==0 else steel)
    m.box(side*73,4.8,0,.45,9.5,108,wall);m.box(side*66,9.4,0,16,.35,109,wall)
m.save('thunder-stands','Main Grandstands','Tiered spectator stands line the two straights.','thunder-stadium')
# Roof lettering is geometry, so it remains visible without external fonts or textures.
m=Mesh()
glyphs={
'T':['11111','00100','00100','00100','00100','00100','00100'],
'H':['10001','10001','10001','11111','10001','10001','10001'],
'U':['10001','10001','10001','10001','10001','10001','01110'],
'N':['10001','11001','11001','10101','10011','10011','10001'],
'D':['11110','10001','10001','10001','10001','10001','11110'],
'E':['11111','10000','10000','11110','10000','10000','11111'],
'R':['11110','10001','10001','11110','10100','10010','10001'],
'O':['01110','10001','10001','10001','10001','10001','01110'],
'M':['10001','11011','10101','10101','10001','10001','10001']}
for letter,ch in enumerate('THUNDERDROME'):
    for row,bits in enumerate(glyphs[ch]):
        for col,bit in enumerate(bits):
            if bit=='1':m.box(63.5+row*.65,9.61,-24+letter*4.15+col*.65,.58,.025,.58,gold)
m.save('thunder-signage','ThunderDrome Roof Sign','Gold circuit lettering on the east grandstand roof.','thunder-stadium',collision=False)
m=Mesh()
for x,z in [(-65,-70),(65,-70),(-65,70),(65,70)]:
    m.box(x,7,z,.55,14,.55,steel);m.box(x,14,z,5,.45,1.5,wall);m.box(x,13.72,z,4.4,.08,1.0,white)
m.save('thunder-floodlights','Floodlight Towers','Four tall floodlight towers mark the perimeter.','thunder-stadium')
m=Mesh();m.box(0,1.2,0,17,2.4,10,wall);m.box(0,2.5,0,18,.25,11,steel);m.box(0,3.5,0,13,2,8,wall);m.box(0,4.55,0,14,.22,9,steel)
for x in (-5,-2.5,0,2.5,5):m.box(x,3.5,4.02,2.05,1.2,.06,neon)
m.save('thunder-control','Race Control','A low control building sits inside the oval.','thunder-stadium')
# Reuse the exact native training coupe geometry and material assignments.
group('thunder-vehicle','Vehicle','Controlled vehicle at the starting grid.')
source_dir=here.parent/'Lobby'
vehicle_doc=json.loads((source_dir/'lobby-3.json').read_text());vehicle=next(r for r in vehicle_doc['rows'] if r['id']=='vehicle-hero');vehicle_bytes=gzip.decompress((source_dir/'lobby-3.bin.gz').read_bytes())
material_base=len(materials);materials.extend(vehicle_doc['materials']);offset=len(blob)
for i in range(vehicle['triangles']):
    start=vehicle['offset']+i*100;blob.extend(vehicle_bytes[start:start+96]);blob.extend(struct.pack('<I',struct.unpack_from('<I',vehicle_bytes,start+96)[0]+material_base))
rows.append(dict(id='vehicle-hero',name='ThunderDrome Coupe',description='Controlled vehicle staged on the starting grid.',kind='surface',parent='thunder-vehicle',position=[-40,0,-45],offset=offset,triangles=vehicle['triangles'],materialSlot=vehicle['materialSlot']+material_base,shadows=True,collision=False))
rows += [dict(id='camera',name='Editor Camera',description='Orbit and frame the circuit.',kind='camera',parent=None,position=[30,40,50],focal=35,sensor=36),
 dict(id='thunder-key',name='Circuit Key Light',description='Warm stadium key.',kind='light',parent=None,position=[0,55,0],direction=[0,-1,0],form=0,colour=[3.4,3.1,2.7],range=180,cone=105,width=4,height=4)]
doc=dict(rows=rows,materials=materials,presets=[dict(id='overview',name='Circuit overview',eye=[185,165,235],target=[0,0,0],fov=.74)],sky=[.16,.22,.26],sun=[-.45,.8,.35],solar=[1.7,1.55,1.3])
(here/'thunderdrome.json').write_text(json.dumps(doc,separators=(',',':'))+'\n');(here/'thunderdrome.bin.gz').write_bytes(gzip.compress(bytes(blob),compresslevel=9,mtime=0));print(len(rows),'rows',len(blob)//100,'triangles')
