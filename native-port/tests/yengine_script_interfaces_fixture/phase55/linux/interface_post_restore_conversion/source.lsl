YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Box a;Reader first;Reader again;Reader throughObject;object boxed;integer after;default{state_entry(){a=new Box();first=a;boxed=first;llSleep(0.1);again=a;throughObject=(Reader)boxed;after=1;}}
