"""Compare the same 12 moving frame pairs, not two static menus. OpenCV + numpy.
Flow-compensated luma residual is a proxy for shimmer: it also includes lighting, antialiasing
and disocclusion. It is not a count of z-fighting triangles. Usage: before-frames after-frames out.json
"""
import json, sys
from pathlib import Path
import cv2 as cv
import numpy as np


def sample(folder):
    # Screen-space crop of the right row, including its armrests and cutouts but not the warm lamp/HUD.
    x0, y0, x1, y1 = 766, 438, 1216, 645
    gy, gx = np.mgrid[0:y1-y0,0:x1-x0].astype('float32'); residuals=[]
    for i in range(688,700):
        def frame(n):
            im=cv.imread(str(folder / f'{n:05d}.png'),cv.IMREAD_GRAYSCALE)
            assert im is not None and im.shape==(720,1280)
            return im[y0:y1,x0:x1].copy()
        a,b=frame(i),frame(i+1)
        # An identical monotone contrast lift aids estimation in these dark interiors;
        # actual residuals are measured on unaltered luma, not the contrast-lifted image.
        lut=np.rint(255*np.sqrt(np.arange(256)/255)).astype('uint8')
        flow=cv.calcOpticalFlowFarneback(lut[a],lut[b],None,.5,3,19,3,5,1.2,0)
        x,y=gx+flow[:,:,0],gy+flow[:,:,1]; valid=(x>=2)&(x<x1-x0-2)&(y>=2)&(y<y1-y0-2)
        bb=cv.remap(b,x,y,cv.INTER_LINEAR); residuals.extend(np.abs(bb.astype('int16')-a)[valid].ravel())
    r=np.asarray(residuals); return {'samples':len(r),'mean_abs_luma_8bit':round(float(np.mean(r)),3),'p99_abs_luma_8bit':float(np.percentile(r,99)),'fraction_gt_8':round(float(np.mean(r>8)),5)}

if __name__=='__main__':
    before,after,out=map(Path,sys.argv[1:]); r={'frame_pairs':'688->689 through 699->700','roi_xyxy':[766,438,1216,645],'before':sample(before),'after':sample(after)}; print(r); out.write_text(json.dumps(r,indent=2)+'\n')
