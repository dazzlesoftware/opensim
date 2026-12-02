YOption allowall;
class Box{public integer number;public constructor(integer n){number=n;}public integer fields(){number+=2;return number;}public integer ctor(){number+=3;return number;}} Box a;integer result;integer after;
default{state_entry(){a=new Box(10);llSleep(0.1);result=a.fields()+a.ctor();after=1;}}
