YOption allowall;
array a; array alias; object first; object value; object missing; integer before; integer after;
default{state_entry(){alias=a;a["k"]=[1,2];before=alias.count;first=(object)alias;value=a["k"];llSleep(0.1);alias.clear();after=a.count;}}
