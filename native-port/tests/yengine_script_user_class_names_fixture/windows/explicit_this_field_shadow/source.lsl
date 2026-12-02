YOption allowall;
class Box{public integer number;public constructor(integer number){this.number=number;}public integer Add(integer number){this.number+=number;return this.number;}} Box a;integer result;integer after;
default{state_entry(){a=new Box(10);llSleep(0.1);result=a.Add(3);after=1;}}
