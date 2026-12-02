YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
integer Mix(object first,integer later){return (integer)first*100+later;} integer Later(){calls++;order=order*10+2;a[0]=20;llSleep(0.1);return 2;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;result=Mix((object)a[0],Later()); after=1;}}
