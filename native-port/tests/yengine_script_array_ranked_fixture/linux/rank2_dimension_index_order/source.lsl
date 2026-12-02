YOption allowall;
integer[,] a; integer order; integer flat; integer result; integer after;
integer First(){order=order*10+1;a.len1=2;return 1;} integer Second(){order=order*10+2;a.len1=4;return 1;}
default{state_entry(){a=new integer[,](2,4);a.len0=7;a.len1=3;flat=a.Index(First(),Second());llSleep(0.1);a[0,1]=91;result=a.Get(0,1);after=1;}}
