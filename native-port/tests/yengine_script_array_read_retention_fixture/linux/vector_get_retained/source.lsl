YOption allowall;
vector[] a;integer result;integer after;integer calls;integer order; integer Mix(vector first,integer second){return (integer)first.x*100+second;} integer Later(){calls++;order=order*10+2;a[0]=<10,20,30>;llSleep(0.1);return 2;} default{state_entry(){a=new vector[](1);a[0]=<1,2,3>;result=Mix(a.Get(0),Later());after=1;}}
