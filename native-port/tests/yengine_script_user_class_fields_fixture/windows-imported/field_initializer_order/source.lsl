YOption allowall;
integer order;integer Mark(integer n){order=order*10+n;return n;} class Box{public integer first=Mark(1);public integer second=Mark(2);public constructor(){order=order*10+3;}} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=order;after=1;}}
