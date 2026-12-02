YOption allowall;
rotation[] input; rotation result; integer after;
default{state_entry(){input=new rotation[](1);input.obj=xmrFixedArrayAllocI(1);llSleep(0.1);result=input.Get(0);after=1;}}
