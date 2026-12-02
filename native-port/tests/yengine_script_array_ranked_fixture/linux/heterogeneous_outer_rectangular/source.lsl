YOption allowall;
integer[,][] a; integer[] child; integer[] alias; integer result; integer after;

default{state_entry(){a=new integer[,][](1,2);child=new integer[](1);child[0]=17;a.Set(0,1,child);alias=a.Get(0,1);llSleep(0.1);result=a[0,1][0];after=1;}}
