YOption allowall;
list[] a;list result;integer after;
default{state_entry(){a=new list[](1);llSleep(0.1);a[0]+=[2];result=a[0];after=1;}}
