"""Independent bounded prefix/type-table reader for unchanged original YObjectCode."""
import struct
class HeaderReader:
 def __init__(self,data):self.data=data;self.i=0
 def take(self,n):
  assert 0<=n<=len(self.data)-self.i
  b=self.data[self.i:self.i+n];self.i+=n;return b
 def integer(self):return struct.unpack("<i",self.take(4))[0]
 def count(self):
  n=self.integer();assert 0<=n<=1000000;return n
 def text(self):
  n=0
  for shift in range(0,35,7):
   b=self.take(1)[0];assert shift<28 or b<=7;n|=(b&127)<<shift
   if b<128:return self.take(n).decode("utf-8")
  raise AssertionError("Bad7bit length")
 def binding(self,index):return {"index":index,"method":self.text(),"signature":self.text()}
 def read(self):
  assert self.take(11)==b"YObjectCode";assert self.integer()==-11
  digest=self.text();assert len(digest)==32
  global_sizes=[self.count() for _ in range(11)];states=[self.text() for _ in range(self.count())];globals=[]
  while True:
   name=self.text()
   if not name:break
   globals.append({"name":name,"type":self.text(),"index":self.count()})
  types=[]
  while True:
   name=self.text()
   if not name:break
   row={"name":name,"file":self.text(),"line":self.integer(),"column":self.integer(),"kind":self.take(1)[0],"index":self.count()}
   if row["kind"]==0:
    row["instance_sizes"]=[self.count() for _ in range(11)];row["virtual_methods"]=self.count();row["base_type"]=self.text();row["rank"]=self.count();row["element_type"]=self.text() if row["rank"] else "";row["bindings"]=[]
    while True:
     slot=self.integer()
     if slot<0:break
     row["bindings"].append(self.binding(slot))
    row["interfaces"]=[{"name":self.text(),"bindings":[self.binding(self.integer()) for _ in range(self.count())]} for _ in range(self.count())]
   elif row["kind"]==1:row["return_type"]=self.text();row["argument_types"]=[self.text() for _ in range(self.count())]
   else:assert row["kind"]in(2,3)
   types.append(row)
  return {"source_hash":digest,"global_sizes":global_sizes,"states":states,"globals":globals,"types":types,"methods_offset":self.i}
