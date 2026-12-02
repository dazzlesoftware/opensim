YOption allowall;
integer[,] a;integer result;integer after;integer calls;integer order;
integer Ix(){calls++;order=order*10+2;llSleep(0.1);return 1;}
default{state_entry(){result=a.Index(Ix(),2); after=1;}}
