YOption allowall;
integer prefix;class Box{public integer number;public constructor(integer n){prefix++;number=n;llSleep(0.1);number+=10;}} Box a; integer result; integer after;
default{state_entry(){a=new Box(4);result=a.number;after=1;}}
