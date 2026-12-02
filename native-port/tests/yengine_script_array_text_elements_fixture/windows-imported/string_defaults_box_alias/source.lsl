YOption allowall;
string[] a; string missing; string empty; string result; object first; object second; object boxed; integer counter; integer after;

default{state_entry(){a=new string[](3);missing=a.Get(0);a[1]="";empty=a[1];first="equal"+(string)counter;second="equal"+(string)counter;a.Set(2,(string)first);boxed=a.Get(2);llSleep(0.1);result=a[2];after=1;}}
