YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer Read():Reader{return 7;}}Reader paramOut;Reader localOut;Reader Echo(Reader p){Reader old=p;llSleep(0.1);paramOut=p;localOut=old;return p;}Box a;Reader alias;Reader returned;integer after;default{state_entry(){a=new Box();alias=a;returned=Echo(alias);after=1;}}
