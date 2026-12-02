YOption allowall;
class Box{public integer number;} Box a;integer result;integer after;
default{state_entry(){a=new Box();llSleep(0.1);result=__native_class_Box_fields(a);after=1;}}
