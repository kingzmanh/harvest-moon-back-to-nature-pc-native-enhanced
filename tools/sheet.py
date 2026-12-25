# sheet.py <run folder> <out.png> <from> <to> [columns] [height] [step]: the test pictures side by side
import sys,glob,re
from PIL import Image
d,out,a,b=sys.argv[1],sys.argv[2],int(sys.argv[3]),int(sys.argv[4])
cols=int(sys.argv[5]) if len(sys.argv)>5 else 4; h=int(sys.argv[6]) if len(sys.argv)>6 else 240; st=int(sys.argv[7]) if len(sys.argv)>7 else 1
f=[x for x in sorted(glob.glob(d+'/shot_*.bmp')) if a<=int(re.search(r'(\d+)\.bmp',x)[1])<=b][::st]
ims=[Image.open(x).convert('RGB') for x in f]; ims=[i.resize((i.width*h//i.height,h)) for i in ims]
w=max(i.width for i in ims); S=Image.new('RGB',(cols*(w+4),-(-len(ims)//cols)*(h+4)),(255,0,255))
for k,i in enumerate(ims): S.paste(i,((k%cols)*(w+4),k//cols*(h+4)))
S.save(out)
