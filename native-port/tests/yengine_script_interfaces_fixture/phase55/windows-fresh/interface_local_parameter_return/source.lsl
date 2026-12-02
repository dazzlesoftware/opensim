YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Reader Echo(Reader p){Reader local=p;llSleep(0.1);return local;}Box a;Reader alias;Reader returned;integer result;integer after;default{state_entry(){a=new Box();alias=a;returned=Echo(alias);result=returned.Read();after=1;}}
