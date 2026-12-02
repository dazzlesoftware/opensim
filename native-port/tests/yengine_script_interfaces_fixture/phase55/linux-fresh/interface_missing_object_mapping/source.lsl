YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}class Other{}Other a;Reader alias;object boxed;integer after;default{state_entry(){a=new Other();boxed=a;llSleep(0.1);alias=(Reader)boxed;after=1;}}
