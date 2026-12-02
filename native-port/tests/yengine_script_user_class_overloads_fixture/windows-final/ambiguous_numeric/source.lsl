YOption allowall;
integer trace; integer calls; integer after;
class Box{public integer Pick(integer x,float y){return 1;}public integer Pick(float x,integer y){return 2;}}Box a;integer result;default{state_entry(){a=new Box();llSleep(0.1);result=a.Pick(1,1);after=1;}}
