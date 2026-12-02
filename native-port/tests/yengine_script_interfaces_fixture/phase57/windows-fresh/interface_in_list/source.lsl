YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer Read():Reader{return 3;}}Box a;Reader alias;list values;integer after;default{state_entry(){a=new Box();alias=a;llSleep(0.1);values=[alias];after=1;}}
