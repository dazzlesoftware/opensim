YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
integer Ix(){calls++;order=order*10+2;a=new integer[](1);a[0]=100;llSleep(0.1);return 0;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;result=a.Get(Ix()); after=1;}}
