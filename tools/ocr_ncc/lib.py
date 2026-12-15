import numpy as np
from PIL import Image
from scipy import ndimage as ndi
def load(f):
    a=np.array(Image.open(f).convert('RGB')).astype(np.int16); return a
def mask_outline(a,lb=140,d=50,smax=60,r=2):
    L=a.mean(2); S=a.max(2)-a.min(2)
    mn=ndi.minimum_filter(L,size=2*r+1)
    return (L>=lb)&(S<=smax)&(mn<=L-d)
def mask_plain(a,thr=190,sat=45):
    return (a.min(2)>=thr)&(a.max(2)-a.min(2)<=sat)
