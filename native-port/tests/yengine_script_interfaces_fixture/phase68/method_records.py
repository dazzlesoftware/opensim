from object_metadata import HeaderReader
import struct

def records(data):
 r=HeaderReader(data);header=r.read();methods={};current=None;source_file=''
 while True:
  k=r.take(1)[0]
  if k==2:assert r.i==len(data);break
  if k==5:
   name=r.text();result=r.text();args=[{'type':r.text(),'name':r.text()}for _ in range(r.count())];methods[name]={'return_type':result,'arguments':args,'records':[]};continue
  if k==0:current=methods[r.text()];continue
  if k==1:current=None;continue
  assert current is not None
  row={'kind':k}
  if k in (3,4):
   row.update(number=r.count(),name=r.text())
   if k==4:row['type']=r.text()
  elif k==6:row['number']=r.count()
  elif k in (20,22,23):pass
  elif k==21:row['type']=r.text()
  else:
   f=r.text()
   if f:source_file=f
   row.update(file=source_file,line=r.integer(),column=r.integer(),opcode=struct.unpack('<h',r.take(2))[0])
   if k==8:row['strings']=[r.text(),r.text()]
   elif k in (9,11,17):row['integers']=[r.integer()]
   elif k in (10,13,18):row['strings']=[r.text()]
   elif k==12:row['strings']=[r.text(),r.text()]+[r.text()for _ in range(r.count())]
   elif k==14:row['strings']=[r.text()]+[r.text()for _ in range(r.count())]
   elif k==15:row['bits']=r.take(8).hex()
   elif k==16:row['bits']=r.take(4).hex()
   elif k==19:row['integers']=[r.count()for _ in range(r.count())]
   else:assert k==7
  current['records'].append(row)
 return {'header':header,'methods':methods}
