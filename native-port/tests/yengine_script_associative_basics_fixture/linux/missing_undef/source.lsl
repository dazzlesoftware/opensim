YOption allowall;
array a; array alias; object first; object value; object missing; integer before; integer after;
default{state_entry(){missing=a["absent"];a["absent"]=undef;before=a.count;first=a.index(0);value=a.value(0);llSleep(0.1);after=a.count;}}
