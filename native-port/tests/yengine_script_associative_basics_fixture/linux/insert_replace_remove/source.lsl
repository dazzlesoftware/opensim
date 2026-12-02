YOption allowall;
array a; array alias; object first; object value; object missing; integer before; integer after;
default{state_entry(){a["b"]=2;a["a"]=1;a["b"]=3;before=a.count;first=a.index(0);value=a.value(0);llSleep(0.1);a["a"]=undef;after=a.count;missing=a["a"];}}
