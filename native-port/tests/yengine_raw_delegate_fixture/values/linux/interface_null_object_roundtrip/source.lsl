YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Reader empty;Reader casted;object boxed;integer after;default{state_entry(){boxed=empty;casted=(Reader)boxed;llSleep(0.1);after=1;}}
