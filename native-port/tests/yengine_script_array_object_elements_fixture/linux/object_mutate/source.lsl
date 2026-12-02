YOption allowall;
object[] input; object backing; object got; integer after;
default{state_entry(){input=new object[](3);backing=input.obj;llSleep(0.1);input[0]="abcdef";input[1]=42;got=input.Get(0);after=1;}}
