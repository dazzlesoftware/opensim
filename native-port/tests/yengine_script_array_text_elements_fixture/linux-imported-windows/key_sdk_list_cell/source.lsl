YOption allowall;
key[] a; list input; key result; object boxed; integer after;

default{state_entry(){a=new key[](1);input=[(key)"01234567-89ab-cdef-0123-456789abcdef"];xmrList2Array(input,0,a,0,1);boxed=xmrFixedArrayGetO(a.obj,0);llSleep(0.1);result=a.Get(0);after=1;}}
