#!/usr/bin/env python3
"""Create Vector Yard's deterministic, editable training-arena mesh pack."""
import gzip, json, math, struct
from pathlib import Path
here=Path(__file__).parent
rows=[]; blob=bytearray(); materials=[]
def colour(hex):
    c=[int(hex[i:i+2],16)/255 for i in (0,2,4)]
    return [x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in c]
def material(name,c,rough=.65,metal=.1):
    materials.append(dict(name=name,colour=colour(c),roughness=rough,metalness=metal)); return len(materials)-1
slate=material('Basalt deck','28383b'); concrete=material('Cool concrete','66797a'); wall=material('Deep marine','152c32'); ivory=material('Warm lane markings','e5d8b4'); orange=material('Signal coral','f5703d'); teal=material('Electric mint','52e2bd',.35,.15); dark=material('Rubber bumpers','101a1d'); steel=material('Brushed steel','869e9c',.35,.65); yellow=material('Training amber','eac462');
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
    def save(self,id,name,desc,parent,position=(0,0,0)):
        offset=len(blob)
        for a,b,c,n,slot in self.tris:
            for p in (a,b,c): blob.extend(struct.pack('<8f',*p,*n,p[0]*.2,p[2]*.2))
            blob.extend(struct.pack('<I',slot))
        rows.append(dict(id=id,name=name,description=desc,kind='surface',parent=parent,position=list(position),offset=offset,triangles=len(self.tris),materialSlot=self.tris[0][-1],shadows=True))

group('yard-ground','Arena foundation','A full-scale open driving pad with clear route markings.')
m=Mesh();m.cylinder(0,0,65,65,-.35,0,slate,128);m.ring(0,0,61,61.2,.015,ivory,128);m.ring(0,0,48,48.12,.016,teal,128);m.ring(0,0,8,8.1,.017,ivory,64);m.save('yard-deck','Vector Yard · Driving Pad','A 130-metre-wide open practice area with a marked outer loop.','yard-ground')
m=Mesh();m.ring(0,0,5,5.15,.025,teal);m.ring(0,0,2.7,2.82,.025,ivory);m.box(0,.03,0,.12,.02,8,ivory);m.box(0,.03,0,8,.02,.12,ivory);m.save('yard-hub','Launch Pad','Flat starting area at the centre of the driving pad.','yard-ground')
group('yard-course','Practice stations','Four spaced exercises with safe approaches and exits.')
m=Mesh()
for x,z in [(-30,-24),(-23,-15),(-30,-6),(-23,3),(-30,12),(-23,21)]:
    m.cylinder(x,z,.42,.08,.02,1.1,orange,16);m.ring(x,z,.29,.36,.12,ivory,16);m.ring(x,z,.17,.23,.65,ivory,16)
m.save('yard-slalom','01 · Slalom Array','Six alternating cones with generous car-width spacing.','yard-course')
m=Mesh();m.ramp(25,-24,7,12,1.3,concrete);m.box(21.4,.25,-24,.18,.4,12,orange);m.box(28.6,.25,-24,.18,.4,12,orange)
m.save('yard-ramp','02 · Elevation Ramp','A wide, shallow ramp with visible edge rails.','yard-course')
m=Mesh()
for z in (14,24,34):
    for x in (19,27):m.box(x,2.3,z,.25,4.6,.25,steel);m.box(x,.15,z,.65,.28,.6,dark)
    m.box(23,4.6,z,8.25,.25,.3,teal)
m.save('yard-gates','03 · Alignment Gates','Three eight-metre-wide frames for controlled steering practice.','yard-course')
m=Mesh()
for x,z,w,d in [(-5,29,8,.35),(-8.8,33,.35,8),(0,37,10,.35)]:
    m.box(x,.7,z,w,1.4,d,dark);m.box(x,1.44,z,w,.09,d,orange)
m.save('yard-bay','04 · Parking Pocket','Sturdy guard rails define a full-scale low-speed parking bay.','yard-course')
# Road markings make the approaches legible from the chase camera.
m=Mesh()
for x in (-34,-19):
    for z in range(-33,32,8):m.box(x,.027,z,.16,.014,4,ivory)
for x in (17,29):
    for z in range(6,43,8):m.box(x,.027,z,.14,.014,3.5,teal)
for z in (25,28,31,34,37,40):m.box(5,.027,z,.14,.014,1.5,yellow)
for z in (-38,-35,-32):m.box(25,.027,z,6,.014,.15,ivory)
m.save('yard-guides','Course Approach Markings','Painted lane guides lead into the slalom, alignment corridor, ramp and parking area.','yard-course')
# 7-segment numerals on physical, freestanding station signs.
m=Mesh()
segments={'1':'bc','2':'abged','3':'abgcd','4':'fgbc'}
positions={'a':(0,.54,.42,.09),'g':(0,0,.42,.09),'d':(0,-.54,.42,.09),'f':(-.22,.27,.09,.48),'b':(.22,.27,.09,.48),'e':(-.22,-.27,.09,.48),'c':(.22,-.27,.09,.48)}
for number,x,z in [('1',-39,25),('2',32,-36),('3',33,8),('4',8,25)]:
    m.box(x,1.0,z,.18,2,.2,steel);m.box(x,2.0,z,1.5,1.5,.3,wall)
    for segment in segments[number]:
        dx,dy,w,h=positions[segment];m.box(x+dx,2+dy,z+.16,w,h,.04,teal)
m.save('yard-signs','Station Number Signs','Numbered pylons identify each training station from the driving surface.','yard-course')
group('yard-architecture','Arena architecture','Open sightlines, boundary safety rails and a start gantry.')
m=Mesh();m.box(0,2.8,-53,16,.16,.35,steel)
for x in (-7.7,7.7):m.box(x,2.6,-53,.35,5.2,.45,steel);m.box(x,.22,-53,1,.42,.9,dark)
m.box(0,5.3,-53,16.4,.62,.5,wall);m.box(0,4.97,-52.72,14.8,.06,.04,teal)
for x in (-5.2,-4.8,4.8,5.2):m.box(x,5.31,-52.72,.1,.28,.04,teal)
m.save('yard-gantry','Vector Yard · Entry Gantry','An entry portal on the far side of the driving pad.','yard-architecture')
m=Mesh()
# A physical ring wall closes the driving area; top strip supplies contrast.
for i in range(128):
    a=2*math.pi*i/128;b=2*math.pi*(i+1)/128
    def p(r,y,t):return (r*math.cos(t),y,r*math.sin(t))
    m.quad(p(63,0,a),p(63,0,b),p(63,1.1,b),p(63,1.1,a),wall)
    m.quad(p(62.9,1.1,a),p(62.9,1.1,b),p(63.1,1.1,b),p(63.1,1.1,a),teal)
m.save('yard-rails','Perimeter Safety Rails','A continuous collision barrier encloses the 130-metre practice pad.','yard-architecture')
m=Mesh()
for x,z in [(-45,-40),(45,-40),(-45,40),(45,40)]:
    m.cylinder(x,z,.24,.18,0,6,steel,12);m.box(x,6.05,z,1.5,.16,.5,wall);m.box(x,5.95,z,1.3,.05,.35,ivory)
m.save('yard-beacons','Boundary Light Masts','Four architectural beacons anchor the practice field.','yard-architecture')
# Reuse the existing native vehicle asset and its inspector rather than inventing
# a stand-in. The practice exercises themselves are only editor geometry.
group('yard-vehicles','Practice vehicle','An existing controlled vehicle asset staged on the launch pad.')
source_dir=here.parent/'Lobby'
vehicle_doc=json.loads((source_dir/'lobby-3.json').read_text())
vehicle=next(r for r in vehicle_doc['rows'] if r['id']=='vehicle-hero')
vehicle_bytes=gzip.decompress((source_dir/'lobby-3.bin.gz').read_bytes())
material_base=len(materials)
materials.extend(vehicle_doc['materials'])
offset=len(blob)
for i in range(vehicle['triangles']):
    start=vehicle['offset']+i*100
    blob.extend(vehicle_bytes[start:start+96])
    blob.extend(struct.pack('<I',struct.unpack_from('<I',vehicle_bytes,start+96)[0]+material_base))
rows.append(dict(id='vehicle-hero',name='Training Coupe',description='Existing controlled vehicle asset · staged on the launch pad for Play mode.',kind='surface',parent='yard-vehicles',position=[0,0,0],offset=offset,triangles=vehicle['triangles'],materialSlot=vehicle['materialSlot']+material_base,shadows=True))

rows += [dict(id='camera',name='Editor Camera',description='Orbit and frame the training arena.',kind='camera',parent=None,position=[20,19,25],focal=35,sensor=36),
 dict(id='yard-key',name='Arena Key Light',description='Broad key light for the training field.',kind='light',parent=None,position=[4,32,6],direction=[-.25,-1,-.25],form=0,colour=[4.2,4,3.5],range=130,cone=105,width=4,height=4),
 dict(id='yard-fill',name='Arena Fill Light',description='Cool fill light for practice obstacles.',kind='light',parent=None,position=[-35,28,-20],direction=[.5,-1,.4],form=0,colour=[2.3,3,3.2],range=120,cone=110,width=4,height=4)]
doc=dict(rows=rows,materials=materials,presets=[dict(id='overview',name='Arena overview',eye=[90,85,110],target=[0,0,0],fov=.74)],sky=[.12,.18,.21],sun=[-.45,.8,.35],solar=[1.7,1.55,1.3])
(here/'training-arena.json').write_text(json.dumps(doc,separators=(',',':'))+'\n')
(here/'training-arena.bin.gz').write_bytes(gzip.compress(bytes(blob),compresslevel=9,mtime=0))
print(len(rows),'rows',len(blob)//100,'triangles')
