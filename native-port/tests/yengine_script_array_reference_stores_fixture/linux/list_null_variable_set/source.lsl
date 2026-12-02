YOption allowall;
list[] a; list missing; list result; list output; integer after;
default{state_entry(){a=new list[](2);missing=a.Get(0);a.Set(1,missing);result=a[1];llSleep(0.1);output=xmrArray2List(a,1,1);after=1;}}
