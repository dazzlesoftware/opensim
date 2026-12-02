YOption allowall;
array a; object k; object other; object first; object value; object missing; integer before; integer after;
default{state_entry(){k=(object)7;other=(object)7;a[k]=k;a[other]=other;first=a.index(0);value=a.value(0);before=a.count;llSleep(0.1);missing=a.index(0);after=a.count;}}
