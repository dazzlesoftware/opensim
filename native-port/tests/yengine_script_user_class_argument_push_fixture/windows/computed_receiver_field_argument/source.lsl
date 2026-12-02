YOption allowall;
class Box{public integer number;public integer Add(integer n){number+=n;return number;}} Box a;integer x;integer result;integer after;integer calls;Box Receiver(){calls++;a.number=5;return a;}
default{state_entry(){a=new Box();a.number=1;llSleep(0.1);result=Receiver().Add(a.number);after=1;}}
