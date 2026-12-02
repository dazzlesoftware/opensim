YOption allowall;
integer[][,] a; integer[,] child; integer[,] alias; integer result; integer after;

default{state_entry(){a=new integer[][,](2);child=new integer[,](1,2);child[0,1]=19;a.Set(1,child);alias=a.Get(1);llSleep(0.1);result=a[1][0,1];after=1;}}
