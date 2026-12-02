YOption allowall;
object[] input; object[] copied; object backing; list output; integer after;
default{state_entry(){input=new object[](3);copied=new object[](3);backing=input.obj;llSleep(0.1);xmrList2Array([1,2.5,"x"],0,input,0,3);xmrArrayCopy(input,0,copied,0,3);output=xmrArray2List(copied,0,3);after=1;}}
