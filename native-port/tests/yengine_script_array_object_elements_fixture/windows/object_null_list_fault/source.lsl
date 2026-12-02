YOption allowall;
object[] input; object backing; list output; integer after;
default{state_entry(){input=new object[](3);backing=input.obj;llSleep(0.1);output=xmrArray2List(input,0,1);after=1;}}
