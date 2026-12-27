"""Small shared meshes for the entrance door and the optional octagonal court lamps.
All shapes and occluders are real geometry in the Y-up donor space. Units are metres.
"""
import bpy, math
from mathutils import Vector, Matrix

def solid(name,rgb,metal,rough,emission=0):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    sh=m.node_tree.nodes['Principled BSDF']
    sh.inputs['Base Color'].default_value=(*rgb,1)
    sh.inputs['Roughness'].default_value=rough
    sh.inputs['Metallic'].default_value=metal
    if emission:
        sh.inputs['Emission Color'].default_value=(1,.448,.125,1)
        sh.inputs['Emission Strength'].default_value=emission
        m.cycles.emission_sampling='FRONT'
    return m

class Form:
    def __init__(self):
        self.v=[]
        self.f=[]
        self.mat=[]
    def band(self,rings,index=0,closed=False):
        n=len(rings[0])
        k=len(self.v)
        for layer,ring in enumerate(rings):
            self.v.extend(ring)
            if layer:
                for i in range(n):
                    a=k+(layer-1)*n
                    j=(i+1)%n
                    self.f.append((a+i,a+j,a+n+j,a+n+i))
                    self.mat.append(index)
        if closed:
            self.f.extend([list(reversed(range(k,k+n))),list(range(len(self.v)-n,len(self.v)))])
            self.mat.extend([index]*2)
    def profile(self,pairs,idx=0,n=8):
        self.band([[(r*math.cos(math.tau*i/n),h,-r*math.sin(math.tau*i/n)) for i in range(n)] for h,r in pairs],idx,True)
    def bar(self,a,b,r,idx=0,n=6):
        a=Vector(a)
        b=Vector(b)
        axis=(b-a).normalized()
        u=axis.orthogonal().normalized()
        v=axis.cross(u)
        self.band([[base+r*(math.cos(math.tau*i/n)*u+math.sin(math.tau*i/n)*v) for i in range(n)] for base in (a,b)],idx,True)
    def mesh(self,name,mats):
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(self.v,[],self.f)
        for m in mats:mesh.materials.append(m)
        mesh.polygons.foreach_set('material_index',self.mat)
        mesh.update()
        return mesh
def mount(group,mesh,name,x,y,z,s=1,theta=0):
    obj=bpy.data.objects.new(name,mesh)
    group.objects.link(obj)
    obj.location=(x,y,z)
    obj.rotation_euler[1]=theta
    obj.scale=(s,s,s)
    return obj

def stage(sc,p,owners):
    grp=bpy.data.collections.new('Cinematic | Gate and floor lamps')
    sc.collection.children.link(grp)
    if p.get('dust',0)>0:
        f=Form()
        f.band([[(-22,h,-13),(-22,h,13),(25,h,13),(25,h,-13)] for h in (-3,21)],0,True)
        m=bpy.data.materials.new('Air | single homogeneous medium')
        m.use_nodes=True
        t=m.node_tree
        t.nodes.remove(t.nodes.get('Principled BSDF'))
        v=t.nodes.new('ShaderNodeVolumeScatter')
        v.inputs['Color'].default_value=(1,1,1,1)
        v.inputs['Density'].default_value=p['dust']
        v.inputs['Anisotropy'].default_value=.275
        t.links.new(v.outputs['Volume'],t.nodes['Material Output'].inputs['Volume'])
        mount(grp,f.mesh('Air',[m]),'Court air',0,0,0).display_type='WIRE'
    if p.get('joinery'):
        f=Form()
        f.band([[(-.052,h,-1.36),(-.052,h,1.36),(.052,h,1.36),(.052,h,-1.36)] for h in (-.88,3.50)],0,True)
        mesh=f.mesh('Rear leaf',[solid('Gate | dark oak',(.087,.039,.016),0,.56)])
        mount(grp,mesh,'Gate | recessed oak backing',19.69,0,.03)
    if not p.get('votives'):return
    f=Form()
    f.profile([(0,.132),(.009,.132),(.015,.128),(.02,.118),(.037,.106),(.05,.1),(.06,.107),(.066,.12),(.076,.12)],0)
    f.profile([(.01,.132),(.014,.133),(.017,.127)],1)
    f.profile([(.048,.103),(.055,.106)],1)
    f.profile([(.075,.119),(.08,.12),(.085,.117)],1)
    f.profile([(.331,.119),(.34,.121),(.35,.14),(.358,.14),(.365,.126),(.371,.118),(.39,.09),(.412,.063),(.433,.046)],0)
    f.profile([(.352,.141),(.358,.141),(.361,.136)],1)
    f.profile([(.425,.053),(.432,.055),(.436,.05),(.445,.032),(.46,.018),(.47,.019),(.478,.014)],1,16)
    for h in [.099,.311]:
        f.profile([(h-.003,.118),(h+.003,.118)],0)
    # Polygonal top ring and hand-forged open lattice. No emissive texture or decal.
    for i in range(24):
        def arc(k):return (.045*math.cos(k*math.tau/24),.517+.045*math.sin(k*math.tau/24),0)
        f.bar(arc(i),arc(i+1),.004,1)
    for i in range(8):
        a=i*math.tau/8
        b=(i+1)*math.tau/8
        def point(t,h,r=.116):
            return Vector((r*((1-t)*math.cos(a)+t*math.cos(b)),h,-r*((1-t)*math.sin(a)+t*math.sin(b))))
        f.bar(point(0,.071),point(0,.338),.008)
        f.bar(point(0,.367,.125),point(0,.43,.049),.0035,1)
        for j in range(2):
            h=.10+.106*j
            for u in (0,1):
                f.bar(point(.5,h),point(u,h+.053),.0026,1)
                f.bar(point(u,h+.053),point(.5,h+.106),.0026,1)
        for h in [.09,.205,.32]:
            f.bar(point(0,h-.004),point(0,h+.004),.0098,1)
    body=f.mesh('Gallery lantern | fretwork',[solid('Burnished bronze',(.158,.086,.035),.91,.34),
                solid('Old gold',(.625,.383,.119),.94,.265)])
    f=Form()
    f.band([[(.098*math.cos(math.tau*i/8),h,-.098*math.sin(math.tau*i/8)) for i in range(8)] for h in (.075,.338)])
    core=f.mesh('Gallery lantern | opal',[solid('Warmed opal',(.35,.21,.115),0,.41,p['votiveLe'])])
    # Find the actual paving, verify placement and keep the metal feet on it.
    bpy.context.view_layer.update()
    dg=bpy.context.evaluated_depsgraph_get()
    for j,(x,z,size,theta) in enumerate(p['votives']):
        hit,loc,n,idx,obj,mat=sc.ray_cast(dg,Vector((x,.6,z)),Vector((0,-1,0)),distance=.75)
        assert hit and abs(loc.y)<.04 and obj.name.startswith(('floor','decals','walls_1st')), (hit,loc,obj)
        y=loc.y
        name='Votive %02d'%(j+1)
        mount(grp,body,name+' | bronze',x,y,z,size,theta)
        o=mount(grp,core,name+' | opal',x,y,z,size,theta)
        owners.append(dict(pane=o.name,centroid=[x,y+.2065*size,z],area=.263*16*.098*math.sin(math.pi/8)*size**2,
            role='votive',Le=[p['votiveLe']*v for v in (1,.448,.125)],support=obj.name,origin=[x,y,z]))
