YOption allowall;
integer[,] a;integer result;integer after;integer calls;integer order;
integer Mix(integer first,integer second){return first*100+second;} integer Later(){calls++;order=order*10+2;a.len1=5;llSleep(0.1);return 2;}
default{state_entry(){a=new integer[,](2,3); result=Mix(a.Index(1,1),Later());after=1;}}
