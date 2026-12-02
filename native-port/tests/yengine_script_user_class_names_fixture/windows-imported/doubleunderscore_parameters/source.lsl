YOption allowall;
class Box{public integer number;public constructor(integer __object){number=__object;}public integer Add(integer __this){return number+__this;}} Box a;integer result;integer after;
default{state_entry(){a=new Box(10);llSleep(0.1);result=a.Add(3);after=1;}}
