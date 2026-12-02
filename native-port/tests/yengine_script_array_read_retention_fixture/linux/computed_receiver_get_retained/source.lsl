YOption allowall;
integer[] a;integer result;integer after;integer calls;integer order;
integer Mix(integer first,integer second){return first*100+second;} integer Later(){calls++;order=order*10+2;a[0]=20;llSleep(0.1);return 2;} integer[] Receiver(){calls++;order=order*10+1;return a;}
default{state_entry(){a=new integer[](1);a[0]=10; result=Mix(Receiver().Get(0),Later());after=1;}}
