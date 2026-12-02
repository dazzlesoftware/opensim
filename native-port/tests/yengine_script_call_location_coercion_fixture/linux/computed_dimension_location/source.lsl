YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
integer Mix(integer first,integer later){return first*100+later;} integer[] Receiver(){calls++;order=order*10+1;return a;} integer Later(){calls++;order=order*10+2;a=new integer[](5);llSleep(0.1);return 2;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;result=Mix(Receiver().len0,Later()); after=1;}}
