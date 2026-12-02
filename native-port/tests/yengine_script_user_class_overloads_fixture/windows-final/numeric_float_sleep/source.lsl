YOption allowall;
integer trace; integer calls; integer after;
class Box{public integer Pick(integer n){trace=trace*10+1;calls++;return n+10;}public float Pick(float n){trace=trace*10+2;calls++;llSleep(0.1);return n+20.5;}} Box a; integer result;float floating;
default{state_entry(){a=new Box();result=a.Pick(3);floating=a.Pick(2.0);after=1;}}
