YOption allowall;
class Box{public integer number;public constructor(integer n){number=n;} public integer Change(){number+=1;a=new Box(100);llSleep(0.1);number+=2;return number;}} Box a; Box alias;integer result;integer after;integer calls;integer order;
Box Receiver(){calls++;order=order*10+1;return a;}
default{state_entry(){a=new Box(10);alias=a;result=Receiver().Change(); after=1;}}
