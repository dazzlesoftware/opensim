YOption allowall;
integer[,] a;integer[,] alias;integer result;integer after;integer calls;integer order;
integer Right(){calls++;order=order*10+3;a.len1=4;llSleep(0.1);return 7;}
default{state_entry(){a=new integer[,](2,3);a[1,1]=10;alias=a;a.Set(1,1,Right());result=xmrFixedArrayGetI(a.obj,5); after=1;}}
