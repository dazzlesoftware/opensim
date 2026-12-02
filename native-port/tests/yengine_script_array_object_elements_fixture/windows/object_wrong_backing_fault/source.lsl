YOption allowall;
object[] input; object backing; object got; integer after;
default{state_entry(){input=new object[](3);input.obj="wrong";backing=input.obj;llSleep(0.1);got=input[-1];after=1;}}
