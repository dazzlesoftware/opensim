YOption allowall;
integer[,] a;integer[,] alias;integer result;integer after;integer calls;integer order;
integer First(){calls++;order=order*10+1;return 1;} integer Second(){calls++;order=order*10+2;a=new integer[,](4,5);llSleep(0.1);return 2;}
default{state_entry(){a=new integer[,](2,3);alias=a;result=a.Index(First(),Second()); after=1;}}
