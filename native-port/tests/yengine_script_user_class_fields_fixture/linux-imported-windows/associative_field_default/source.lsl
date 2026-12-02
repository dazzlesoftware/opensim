YOption allowall;
class Box{public array items;} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=a.items.count;after=1;}}
