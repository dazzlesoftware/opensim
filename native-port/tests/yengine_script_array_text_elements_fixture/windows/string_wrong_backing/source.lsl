YOption allowall;
string[] a; string result; integer after;

default{state_entry(){a=new string[](1);a.obj=xmrFixedArrayAllocI(1);llSleep(0.1);result=a.Get(0);after=1;}}
