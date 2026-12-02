YOption allowall;
array a; array alias; object first; object value; object missing; integer before; integer after;
default{state_entry(){a[3]="c";a[1]="a";a[2]="b";before=a.count;first=a.index(1);value=a.value(1);llSleep(0.1);missing=a.index(2);after=a.count;}}
