YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer Read():Reader{return 7;}}Reader Echo(Reader p){llSleep(0.1);return p;}Box a;Reader alias;Reader returned;integer after;default{state_entry(){a=new Box();alias=a;llSleep(0.1);returned=Echo(alias);after=1;}}
