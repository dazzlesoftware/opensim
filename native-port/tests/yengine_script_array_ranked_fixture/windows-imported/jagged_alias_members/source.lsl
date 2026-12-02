YOption allowall;
integer[][] a; integer[] child; integer[] alias; integer result; integer flat; integer total; integer after;

default{state_entry(){a=new integer[][](2);child=new integer[](2);child[1]=73;a.Set(0,child);a[1]=child;alias=a.Get(0);flat=a.Index(1);total=a.Length;llSleep(0.1);alias[1]=83;result=a[1][1];after=1;}}
