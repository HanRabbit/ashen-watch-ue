"""Blender --background -P bind_fingers.py -- SOURCE_TRIPO.fbx OUT.fbx.
Rest-shape-preserving edge splits only on the hands. Keep the original UVs/material slot.
Landmarks in Blender metres, measured across the actual Tripo mesh, NOT the asymmetric auto-rig.
"""
from pathlib import Path
import bpy, sys, math
from mathutils import Vector
from mathutils.bvhtree import BVHTree
src,out=sys.argv[-2:]; bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(Path(src).resolve()),use_anim=False)
arm=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE');mesh=next(o for o in bpy.context.scene.objects if o.type=='MESH')
arm.animation_data_clear(); arm.data.pose_position='REST'; arm.name='Armature'; assert len(arm.data.bones)==41
for b in arm.pose.bones:b.matrix_basis.identity()
# X is toward the thumb, +/-Y along the fingers, Z through the thickness. Preserve the fused web volume.
paths={'Thumb':[(.010,.392),(.0195,.414),(.0251,.4295)],'Index':[(.0035,.415),(.0045,.441),(.0061,.462)],'Middle':[(-.005,.414),(-.0065,.442),(-.0075,.467)],'Ring':[(-.0165,.411),(-.019,.438),(-.0202,.461)],'Little':[(-.026,.402),(-.030,.429),(-.0286,.450)]}
def select(ob):
 bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);bpy.context.view_layer.objects.active=ob
select(mesh);bpy.ops.object.mode_set(mode='EDIT');bpy.ops.mesh.select_all(action='DESELECT');bpy.ops.object.mode_set(mode='OBJECT');before=len(mesh.data.vertices)
for v in mesh.data.vertices:
 p=mesh.matrix_world@v.co; v.select=abs(p.y)>.383 and .69<p.z<.79
bpy.ops.object.mode_set(mode='EDIT');bpy.ops.mesh.subdivide(number_cuts=2,smoothness=0);bpy.ops.object.mode_set(mode='OBJECT')
assert before<len(mesh.data.vertices)<before+6000
verts=[mesh.matrix_world@v.co for v in mesh.data.vertices];tree=BVHTree.FromPolygons(verts,[p.vertices[:] for p in mesh.data.polygons]); inv=arm.matrix_world.inverted()
def centre(x,y):
 a=tree.ray_cast(Vector((x,y,.81)),Vector((0,0,-1)),.13)[0];b=tree.ray_cast(Vector((x,y,.68)),Vector((0,0,1)),.13)[0];assert a and b,(x,y)
 return inv@Vector((x,y,(a.z+b.z)*.5))
select(arm);bpy.ops.object.mode_set(mode='EDIT')
for side,sign in [('L',1),('R',-1)]:
 # The source auto-rig's elbow is 3–4 cm in front of the visible forearm even in rest
 # space. Swinging that pivot around pulled the radius and sleeve into a rubber arc.
 def move(name,point):
  bone=arm.data.edit_bones[side+'_'+name]; bone.translate(inv@Vector(point)-bone.head)
 move('Forearm',(-.021,.268*sign,.750));move('ForearmTwist01',(-.021,.268*sign,.750));
 move('ForearmTwist02',(-.016,.323*sign,.750));move('Hand',(-.010,.377*sign,.749));
 wrist=arm.data.edit_bones[side+'_Hand']
 for digit,pt in paths.items():
  h,mid,t=[centre(x,y*sign) for x,y in pt]; parent=wrist
  for i,(a,b) in enumerate([(h,mid),(mid,t)]):
   bone=arm.data.edit_bones.new(f'{side}_{digit}0{i+1}');bone.head=a;bone.tail=b;bone.parent=parent;bone.use_connect=(i==1);bone.align_roll(Vector((0,0,1)));parent=bone
bpy.ops.object.mode_set(mode='OBJECT'); assert len(arm.data.bones)==61
sel={g.name:g for g in mesh.vertex_groups}; groups={f'{s}_{d}0{k}':mesh.vertex_groups.new(name=f'{s}_{d}0{k}') for s in 'LR' for d in paths for k in (1,2)}
def smooth(a,b,x):t=min(1,max(0,(x-a)/(b-a)));return t*t*(3-2*t)
# Correct the overly broad biceps-to-wrist envelope on exposed skin. Retain authored
# cloth/sleeve influences below the bare limb and ease into the untouched shoulder.
for v,p in zip(mesh.data.vertices,verts):
 y=abs(p.y);side='L' if p.y>0 else 'R';mix=smooth(.20,.245,y)*(1-smooth(.368,.390,y))*smooth(.700,.723,p.z)
 if mix<=0:continue
 old=[(mesh.vertex_groups[e.group],e.weight) for e in v.groups if e.weight>0]
 fore=smooth(.248,.290,y); roll=smooth(.280,.366,y)
 weights={g.name:w*(1-mix) for g,w in old}
 for name,f in [('UpperarmTwist02',1-fore),('ForearmTwist01',fore*(1-roll)),('ForearmTwist02',fore*roll)]:
  n=side+'_'+name;weights[n]=weights.get(n,0)+f*mix
 for g,_ in old:g.remove([v.index])
 w=sorted(((w,n) for n,w in weights.items() if w>.00001),reverse=True)[:4];total=sum(i for i,_ in w)
 for amt,n in w:mesh.vertex_groups[n].add([v.index],amt/total,'REPLACE')
for v,p in zip(mesh.data.vertices,verts):
 x,y=p.x,abs(p.y)
 if not (.350<y and .69<p.z<.79):continue
 side='L' if p.y>0 else 'R'; old=[(mesh.vertex_groups[e.group],e.weight) for e in v.groups if e.weight>0]; assert old
 # Gradually hand the sleeve to the palm at the visible wrist; don't leave palm vertices on twist helpers.
 palm=smooth(.357,.395,y); weights={g.name:w*(1-palm) for g,w in old};wn=side+'_Hand';weights[wn]=weights.get(wn,0)+palm
 scores=[]
 for d,(a,b,c) in paths.items():
  A,B=(a,b) if y<b[1] else (b,c);t=max(0,min(1,(y-A[1])/(B[1]-A[1])));line=A[0]+(B[0]-A[0])*t
  dist2=(x-line)**2+max(0,y-c[1])**2+max(0,a[1]-y)**2
  scores.append((dist2,d))
 best=min(vv for vv,_ in scores); wD={d:math.exp(-(vv-best)/(2*(.0020**2))) for vv,d in scores}; total=sum(wD.values());parts={}
 for d,(a,b,c) in paths.items():
  k=wD[d]/total*smooth(a[1]-.004,a[1]+.009,y);bend=smooth(b[1]-.007,b[1]+.007,y);parts[f'{side}_{d}01']=k*(1-bend);parts[f'{side}_{d}02']=k*bend
 remain=max(0,1-sum(parts.values()));weights={n:w*remain for n,w in weights.items()};weights.update(parts)
 for g,_ in old:g.remove([v.index])
 # No surprise influence pruning by FBX or the target GPU. Preserve normalization at shared web creases.
 w=sorted(((w,n) for n,w in weights.items() if w>.00001),reverse=True)[:4];den=sum(i for i,_ in w); assert den>.90
 for amt,n in w:mesh.vertex_groups[n].add([v.index],amt/den,'REPLACE')
for n,g in groups.items():assert sum(any(e.group==g.index and e.weight>.30 for e in v.groups) for v in mesh.data.vertices)>3,n
# Material comes from the runtime weave and original texture set. Do not embed or import duplicate textures.
assert len(mesh.data.materials)==1; mesh.data.materials[0]=bpy.data.materials.new('TripoGreyHandSlot')
select(arm);mesh.select_set(True);Path(out).parent.mkdir(exist_ok=True,parents=True)
bpy.ops.export_scene.fbx(filepath=str(Path(out).resolve()),use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,use_mesh_modifiers=False,mesh_smooth_type='FACE',axis_forward='-Y',axis_up='Z',path_mode='STRIP',embed_textures=False)
print('GREY_HAND_RIG',len(arm.data.bones),before,len(mesh.data.vertices),list(groups))
