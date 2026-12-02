YOption allowall;
string[] a; list output; integer after;

default{state_entry(){a=new string[](1);llSleep(0.1);output=xmrArray2List(a,0,1);after=1;}}
