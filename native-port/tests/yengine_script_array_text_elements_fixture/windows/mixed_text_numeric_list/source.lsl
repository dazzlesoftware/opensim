YOption allowall;
string[] a; key[] b; integer[] c; list input; list output; string left; string right; integer after;
default{state_entry(){a=new string[](2);b=new key[](2);c=new integer[](1);input=[19,2.5];xmrList2Array(input,0,a,0,2);left=a.Get(0);right=a[1];output=xmrArray2List(a,0,2);llSleep(0.1);xmrArrayCopy(a,0,b,0,2);after=1;}}
