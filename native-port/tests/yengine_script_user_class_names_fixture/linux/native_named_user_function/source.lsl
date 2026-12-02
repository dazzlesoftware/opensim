YOption allowall;
class Box{public integer number;} integer __native_class_Box_allocate(){return 23;} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=__native_class_Box_allocate();after=1;}}
