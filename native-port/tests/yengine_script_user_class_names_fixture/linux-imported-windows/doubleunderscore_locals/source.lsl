YOption allowall;
class Box{public integer number;public constructor(integer n){integer __this=n+1;integer __object=__this+2;number=__object;}public integer Read(){integer __this=4;integer __object=5;return number+__this+__object;}} Box a;integer result;integer after;
default{state_entry(){a=new Box(10);llSleep(0.1);result=a.Read();after=1;}}
