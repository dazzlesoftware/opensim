YOption allowall;
list[] input; list[] copy; list shared; object previous; object nil; list converted;
integer before_length; integer before_same; integer after_length; integer shared_length; integer after_same; integer heap_before; integer heap_after; integer after;
default{state_entry(){input=new list[](1);input[0]=[1];copy=new list[](1);xmrArrayCopy(input,0,copy,0,1);shared=input.Get(0);previous=(object)shared;shared+="long";before_length=llGetListLength(input.Get(0));before_same=(previous==(object)input.Get(0));heap_before=xmrHeapUsed();llSleep(0.1);shared+="z";after_length=llGetListLength(input[0]);shared_length=llGetListLength(shared);after_same=(previous==(object)input.Get(0));heap_after=xmrHeapUsed();after=1;converted=xmrArray2List(input,0,1);}}
