YOption allowall;
integer[,] a;integer[,] alias;integer result;integer after;integer calls;integer order;
integer Dim(){calls++;order=order*10+2;a=new integer[,](4,5);llSleep(0.1);return 1;}
default{state_entry(){a=new integer[,](2,3);alias=a;result=a.Length(Dim()); after=1;}}
