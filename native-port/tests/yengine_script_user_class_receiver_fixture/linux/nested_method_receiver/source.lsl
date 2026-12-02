YOption allowall;
class Box{public integer number;public constructor(integer n){number=n;} public integer Inner(){a=new Box(100);llSleep(0.1);number+=2;return number;} public integer Outer(){number+=1;integer r=Inner();number+=4;return r+number;}} Box a; Box alias;integer result;integer after;integer calls;integer order;

default{state_entry(){a=new Box(10);alias=a;result=a.Outer(); after=1;}}
