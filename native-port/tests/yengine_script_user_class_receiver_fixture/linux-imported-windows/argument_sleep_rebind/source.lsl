YOption allowall;
class Box{public integer number;public constructor(integer n){number=n;} public integer Add(integer n){number+=n;return number;}} Box a; Box alias;integer result;integer after;integer calls;integer order;
integer Arg(){calls++;a=new Box(100);llSleep(0.1);return 3;}
default{state_entry(){a=new Box(10);alias=a;result=a.Add(Arg()); after=1;}}
