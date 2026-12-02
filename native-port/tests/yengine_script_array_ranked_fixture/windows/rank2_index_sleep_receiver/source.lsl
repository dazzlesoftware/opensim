YOption allowall;
integer[,] a; integer[,] alias; integer order; integer calls; integer after;
integer[,] Base(){calls++;order=order*10+1;return a;} integer First(){order=order*10+2;return 1;} integer Second(){order=order*10+3;a=new integer[,](1,1);llSleep(0.1);return 2;} integer Right(){order=order*10+4;return 77;}
default{state_entry(){a=new integer[,](2,3);alias=a;Base()[First(),Second()]=Right();after=1;}}
