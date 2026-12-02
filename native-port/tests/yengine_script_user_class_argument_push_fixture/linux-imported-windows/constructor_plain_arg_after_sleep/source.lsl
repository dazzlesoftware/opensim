YOption allowall;
integer x;integer calls;class Box{public integer number;public constructor(integer n,integer m){number=n*100+m;}} Box a;integer result;integer after;integer Arg2(){calls++;x=5;llSleep(0.1);return 2;}
default{state_entry(){x=1;a=new Box(x,Arg2());result=a.number;after=1;}}
