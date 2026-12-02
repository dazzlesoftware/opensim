YOption allowall;
array a; array alias; object first; object value; object missing; integer before; integer after;
default{state_entry(){a[1]=10;a[[1]]=20;a["x"]=30;a[["x"]]=40;before=a.count;first=a[1];value=a["x"];llSleep(0.1);after=a.count;}}
