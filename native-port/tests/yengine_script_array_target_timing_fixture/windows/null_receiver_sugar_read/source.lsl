YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
integer[] Receiver(){calls++;order=order*10+1;return undef;} integer Ix(){calls++;order=order*10+2;llSleep(0.1);return 0;} integer Right(){calls++;order=order*10+3;return 7;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;result=Receiver()[Ix()]; after=1;}}
