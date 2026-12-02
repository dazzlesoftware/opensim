YOption allowall;
class Box{public integer[] values;} Box a;integer[] alias;integer result;integer after;
default{state_entry(){a=new Box();a.values=new integer[](1);a.values[0]=10;alias=a.values;llSleep(0.1);alias[0]=17;result=a.values[0];after=1;}}
