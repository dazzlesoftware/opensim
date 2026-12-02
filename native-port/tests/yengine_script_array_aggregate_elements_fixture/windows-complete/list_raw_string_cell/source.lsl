YOption allowall;
list[] input; list result; object raw; integer after;
default{state_entry(){input=new list[](1);raw=input.obj;xmrFixedArraySetO(raw,0,"wrong");llSleep(0.1);result=input.Get(0);after=1;}}
