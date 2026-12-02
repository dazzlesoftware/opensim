YOption allowall;
list[] input; list result; object boxed; object nil; integer was_null; integer after;
default{state_entry(){input=new list[](1);llSleep(0.1);result=input.Get(0);boxed=(object)result;was_null=(boxed==nil);after=1;}}
