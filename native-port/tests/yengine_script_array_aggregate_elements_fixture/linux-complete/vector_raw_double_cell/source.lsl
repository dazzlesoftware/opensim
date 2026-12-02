YOption allowall;
vector[] input; vector result; object raw; integer after;
default{state_entry(){input=new vector[](1);raw=input.obj;xmrFixedArraySetO(raw,0,1.5);llSleep(0.1);result=input[0];after=1;}}
