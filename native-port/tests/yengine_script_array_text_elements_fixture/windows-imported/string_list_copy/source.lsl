YOption allowall;
string[] a; string[] b; list input; list output; string result; integer after;

default{state_entry(){a=new string[](2);b=new string[](2);input=["alpha"," "];xmrList2Array(input,0,a,0,2);output=xmrArray2List(a,0,2);llSleep(0.1);xmrArrayCopy(a,0,b,0,2);result=b.Get(1);after=1;}}
