YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=4;public integer Read():Reader{n+=1;llSleep(0.1);return n+10;}}Box a;Reader alias;integer result;integer after;default{state_entry(){a=new Box();alias=a;result=alias.Read();after=1;}}
