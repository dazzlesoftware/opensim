YOption allowall;
string[] a;string prior;string result;integer after;
default{state_entry(){a=new string[](1);a[0]="A";prior=a[0];llSleep(0.1);a[0]+="B";result=a.Get(0);after=1;}}
