YOption allowall;
class Box{public integer number;public constructor(integer n){number=n;}public Box Self(){return this;}} Box a;Box alias;integer result;integer after;
default{state_entry(){a=new Box(10);llSleep(0.1);alias=a.Self();alias.number=17;result=a.number;after=1;}}
