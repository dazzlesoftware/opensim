YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
integer[] Receiver(){calls++;order=order*10+1;return a;} integer Ix(){calls++;order=order*10+2;a=new integer[](1);a[0]=100;llSleep(0.1);return 0;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;result=Receiver().Get(Ix()); after=1;}}
