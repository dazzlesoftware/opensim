YOption allowall;
integer x;integer calls;class Box{public integer number;public integer Add(integer n,integer m){number=n*100+m;return number;}} Box a;integer result;integer after;integer Arg2(){calls++;x=5;llSleep(0.1);return 2;}
default{state_entry(){a=new Box();x=1;result=a.Add(x,Arg2());after=1;}}
