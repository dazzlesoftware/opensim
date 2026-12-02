YOption allowall;
integer[] a;integer result;integer after;integer calls;integer order;
integer[] Receiver(){calls++;order=order*10+1;return undef;} integer Ix(){calls++;order=order*10+2;llSleep(0.1);return 7;}
default{state_entry(){result=Receiver().Index(Ix()); after=1;}}
