YOption allowall;
key[] a; key[] b; list input; list output; key result; integer after;

default{state_entry(){a=new key[](1);b=new key[](1);input=["01234567-89ab-cdef-0123-456789abcdef"];xmrList2Array(input,0,a,0,1);output=xmrArray2List(a,0,1);llSleep(0.1);xmrArrayCopy(a,0,b,0,1);result=b[0];after=1;}}
