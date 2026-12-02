YOption allowall;
object[] input; object backing; object first; integer after;
default{state_entry(){input=new object[](3);backing=input.obj;first=input[0];llSleep(0.1);after=(input[0]==input[1]);}}
