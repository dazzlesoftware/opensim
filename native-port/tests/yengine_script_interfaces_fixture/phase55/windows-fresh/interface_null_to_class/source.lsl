YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}Reader empty;Box back;integer after;default{state_entry(){llSleep(0.1);back=(Box)empty;after=1;}}
