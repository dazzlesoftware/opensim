YOption allowall;
class Box{public integer number;public constructor(integer n){number=n;} public integer Add(integer n){llSleep(0.1);number+=n;return number;}} Box a; Box alias;integer result;integer after;integer calls;integer order;
Box Receiver(){calls++;order=order*10+1;return a;} integer Arg(){calls++;order=order*10+2;a=new Box(100);return 3;}
default{state_entry(){a=new Box(10);alias=a;result=Receiver().Add(Arg()); after=1;}}
