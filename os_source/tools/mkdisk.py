#!/usr/bin/env python3
"""Create a 64 MB FAT16 SD image. usage: mkdisk.py out.img file..."""
import sys,struct,os
SPC,RSVD,NF,ROOT,TOTAL,FATSZ=4,1,2,512,131072,128
img=bytearray(TOTAL*512)
struct.pack_into('<3s8sHBHBHHBHHHII',img,0,b'\xeb\x3c\x90',b'FLYOS   ',512,SPC,RSVD,NF,ROOT,0,0xF8,FATSZ,63,255,0,TOTAL)
struct.pack_into('<BBBI11s8s',img,36,0x80,0,0x29,0x46,b'FLYSD      ',b'FAT16   ')
img[510:512]=b'\x55\xaa'
root=(RSVD+NF*FATSZ)*512; data=root+ROOT*32
fat=[0xFFF8,0xFFFF]; slot=0
for path in sys.argv[2:]:
    blob=open(path,'rb').read(); n=(len(blob)+SPC*512-1)//(SPC*512); first=len(fat) if n else 0
    for i in range(n): fat.append(len(fat)+1 if i<n-1 else 0xFFFF)
    if n: img[data+(first-2)*SPC*512:][:0]; o=data+(first-2)*SPC*512; img[o:o+len(blob)]=blob
    stem,_,ext=os.path.basename(path).upper().partition('.')
    struct.pack_into('<8s3sB14xHI',img,root+slot*32,stem.ljust(8).encode(),ext.ljust(3).encode(),32,first,len(blob)); slot+=1
for f in range(NF):
    for i,v in enumerate(fat): struct.pack_into('<H',img,(RSVD+f*FATSZ)*512+i*2,v)
open(sys.argv[1],'wb').write(img)
