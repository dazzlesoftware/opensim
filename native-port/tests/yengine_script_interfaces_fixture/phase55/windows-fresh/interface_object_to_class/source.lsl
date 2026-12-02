YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Box a;Reader alias;object boxed;Box back;integer after;default{state_entry(){a=new Box();alias=a;boxed=alias;llSleep(0.1);back=(Box)boxed;after=1;}}
