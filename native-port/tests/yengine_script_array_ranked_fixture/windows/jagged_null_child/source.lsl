YOption allowall;
integer[][] a; integer[] child; integer result; integer after;

default{state_entry(){a=new integer[][](1);child=a.Get(0);llSleep(0.1);result=a[0][0];after=1;}}
