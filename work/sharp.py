import sys,numpy as np
from PIL import Image
def lapvar(p,crop=None):
    im=Image.open(p).convert('L')
    if crop: im=im.crop(crop)
    a=np.asarray(im,dtype=float)
    l=a[1:-1,1:-1]*4-a[:-2,1:-1]-a[2:,1:-1]-a[1:-1,:-2]-a[1:-1,2:]
    return l.var(), im.size
if __name__=='__main__':
    for p in sys.argv[1:]: print(p,*lapvar(p))
