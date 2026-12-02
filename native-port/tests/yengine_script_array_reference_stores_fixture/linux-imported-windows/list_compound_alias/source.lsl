YOption allowall;
list[] a;list prior;list result;integer after;
default{state_entry(){a=new list[](1);a[0]=[1];prior=a[0];llSleep(0.1);a[0]+=[2];result=a.Get(0);after=1;}}
