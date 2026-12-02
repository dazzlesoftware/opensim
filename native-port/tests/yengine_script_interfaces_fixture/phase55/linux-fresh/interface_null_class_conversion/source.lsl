YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Box empty;Reader alias;object boxed;integer after;default{state_entry(){alias=(Reader)empty;boxed=alias;llSleep(0.1);after=1;}}
