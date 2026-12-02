YOption allowall;
array a; array alias; object first; object value; object missing; integer before; integer after;
default{state_entry(){a[1]=10;a[1.0]=20;a["1"]=30;a[<1,2,3>]=40;a[<0,0,0,1>]=50;a[[1,2]]=60;before=a.count;first=a.index(0);value=a.value(0);llSleep(0.1);after=a.count;}}
