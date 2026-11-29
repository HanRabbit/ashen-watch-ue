"""Export matched, ungraded packaged frames and a full-speed side-by-side motion study."""
import csv, json, re, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

root, dest = map(Path, sys.argv[1:]); final=root/'final'; dest.mkdir(exist_ok=True)
old, new, off=root/'before', final/'after', final/'no-air'
ident=(new/'archive-identity.json').read_bytes()
for d in (old, new, off, final/'GreyFlight', final/'BlackPatrol', final/'live', final/'route'):
    assert (d/'result.txt').read_text().startswith('PASS '), d
    if d!=old: assert (d/'archive-identity.json').read_bytes()==ident, d
for d in (new,off):
    for file in ('views.csv','renderer.txt'): assert (d/file).read_bytes()==(old/file).read_bytes()
log=(new/'game.log').read_text(); assert 'ASH_CRYPT_VOTIVE_MOUNTED' in log and 'ASH_CELLAR_EARTH visible_slots=1' in log
seats={}
for name, tris, *coords in re.findall(r'ASH_VIGIL_SEAT (\w+) tris=(\d+) min=X=([-.\d]+) Y=([-.\d]+) Z=([-.\d]+) max=X=([-.\d]+) Y=([-.\d]+) Z=([-.\d]+)',log):
    lo,hi=np.reshape(list(map(float,coords)),(2,3)); assert min(hi-lo)>20 and int(tris)>50000, name
    seats[name]=[int(tris),lo.tolist(),hi.tolist()]
assert set(seats)=={'CellarStillage','LinenAumbry','ChoirTriptych','QuireStalls','OssuaryBay'}
font=ImageFont.truetype('/System/Library/Fonts/STHeiti Light.ttc',22)
def sheet(a,b,groups,labels,filename):
    w,h=640,360; out=Image.new('RGB',(2*w+3,len(groups)*(h+42)), '#17181a'); pen=ImageDraw.Draw(out)
    for i,(name,title) in enumerate(groups):
        for j,d in enumerate((a,b)):
            with Image.open(d/(name+'.png')) as im: out.paste(im.convert('RGB').resize((w,h),Image.Resampling.LANCZOS),(j*(w+3),i*(h+42)+42))
            pen.text((j*(w+3)+12,i*(h+42)+8),f'{labels[j]}  ·  {title}',font=font,fill='#ded7c9')
    out.save(dest/filename,quality=94,subsampling=0)
sheet(old,new,[('cellar','地窖'),('store','旧储藏室'),('choir','教堂唱诗席')],['上一版','本版'],'interiors.jpg')
sheet(off,new,[('west-light','教堂西窗'),('cellar-stair','庭院下行梯口')],['局部尘光关闭','本版局部尘光开启'],'dust.jpg')
# Two segments use identical performances and matched cameras in the old and new packages.
# Show half a second of lead-in; never slow down playback or normalize exposure.
clips=[]; summaries={}
for role,first,last,k,label in [('GreyFlight',141,235,'grey','灰影'),('BlackPatrol',180,240,'black','黑影')]:
    pre=root/('pre-'+role); post=final/role; frame=[]
    for d in (pre,post):
        rows=list(csv.DictReader((d/'poses.csv').open())); assert len(rows)==241 and max(int(p['live_particles']) for p in rows)<=224
        assert (d/'result.txt').read_text().startswith('PASS ')
        frame.append(rows)
    assert [p[k+'_mode'] for p in frame[0]]==[p[k+'_mode'] for p in frame[1]]
    def motion(p):
        wr=lambda i: np.array([float(v) for v in re.findall(r'[XYZ]=(-?[\d.]+)',p[i][k+'_wrist_cm'])]); start=next(i for i,v in enumerate(p) if v[k+'_mode']=='6');end=max(i for i,v in enumerate(p) if v[k+'_mode']=='7');a=min(start+12,end)
        return round(float(np.linalg.norm(wr(end)-wr(a))),2)
    summaries[k]={'late_guard_net_wrist_cm_old_new':[motion(p) for p in frame]}
    if k=='grey': summaries[k]['lowest_toe_cm']=min(float(p[m]) for p in frame[1] for m in ('grey_L_toe_cm','grey_R_toe_cm'))
    header=Image.new('RGB',(1280,42),'#17181a');pen=ImageDraw.Draw(header)
    for i,title in enumerate(['上一版','本版']): pen.text((12+i*640,8),title+'  ·  '+label+'遇光后撤',fill='#ded7c9',font=font)
    banner=root/(role+'.png');header.save(banner);clip=root/(role+'.mp4'); clips.append(clip)
    cmd=['ffmpeg','-loglevel','error','-y'];
    for d in (pre,post): cmd+=['-framerate','30','-start_number',str(first),'-i',str(d/'film/%04d.png')]
    cmd+=['-i',str(banner),'-filter_complex','[0:v]scale=640:360[a];[1:v]scale=640:360[b];[a][b]hstack,pad=1280:402:0:42[body];[body][2:v]overlay=0:0','-frames:v',str(last-first+1),'-c:v','libx264','-crf','17','-pix_fmt','yuv420p',str(clip)];subprocess.run(cmd,check=True)
manifest=root/'vigil-film.txt'; manifest.write_text(''.join("file '"+str(p)+"'\n" for p in clips));subprocess.run(['ffmpeg','-loglevel','error','-y','-f','concat','-safe','0','-i',str(manifest),'-c','copy','-movflags','+faststart',str(dest/'lantern-response.mp4')],check=True)
(dest/'verification.json').write_text(json.dumps({'bounds_cm_and_rendered_triangles':seats,'motion_stage':summaries,'source_captures':str(root),'results':{n:(final/n/'result.txt').read_text() for n in ['after','no-air','GreyFlight','BlackPatrol','live','route']}},indent=2)+'\n'); print(summaries)
