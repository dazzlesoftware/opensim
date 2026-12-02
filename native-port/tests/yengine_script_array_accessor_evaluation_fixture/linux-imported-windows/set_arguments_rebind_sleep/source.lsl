YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
integer Ix(){calls++;order=order*10+2;return 0;} integer Right(){calls++;order=order*10+3;a=new integer[](1);a[0]=100;llSleep(0.1);return 7;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;a.Set(Ix(),Right());result=a[0]; after=1;}}
