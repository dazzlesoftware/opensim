YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Reader alias;object boxed;integer after;default{state_entry(){boxed=3;llSleep(0.1);alias=(Reader)boxed;after=1;}}
