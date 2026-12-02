YOption allowall;
class Box{public integer number;public integer Read(){return number;}} Box a; integer result; integer after;
default{state_entry(){llSleep(0.1);result=a.Read();after=1;}}
