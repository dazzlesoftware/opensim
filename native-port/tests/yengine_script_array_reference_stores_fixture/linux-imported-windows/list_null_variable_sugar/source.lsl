YOption allowall;
list[] a;list missing;list result;list output;integer after;
default{state_entry(){a=new list[](2);missing=a[0];a[1]=missing;result=a.Get(1);llSleep(0.1);output=xmrArray2List(a,1,1);after=1;}}
