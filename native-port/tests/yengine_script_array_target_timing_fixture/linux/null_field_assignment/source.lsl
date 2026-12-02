YOption allowall;
integer[] a;integer[] alias;integer result;integer after;integer calls;integer order;
object Right(){calls++;order=order*10+3;llSleep(0.1);return alias.obj;}
default{state_entry(){a=new integer[](1);a[0]=10;alias=a;a=undef;a.obj=Right(); after=1;}}
