YOption allowall;
integer trace; integer calls; integer after;
class Box{public integer Pick(integer n){return n;}public float Pick(integer n){return (float)n;}}Box a;integer result;default{state_entry(){a=new Box();llSleep(0.1);result=a.Pick(1);after=1;}}
