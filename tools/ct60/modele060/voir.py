import sys,numpy as np
from PIL import Image
f,k,o=sys.argv[1],int(sys.argv[2]),sys.argv[3]
d=np.fromfile(f,'>u2').reshape(-1,320*464); s=d[k][320*224:].reshape(240,320)
Image.fromarray(np.stack([(s>>11)*8,((s>>5)&63)*4,(s&31)*8],-1).astype('uint8')).save(o)
