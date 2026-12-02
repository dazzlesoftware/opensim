YOption allowall;
interface Reader{integer Read();}class Box:Reader{public integer n=7;public integer Read():Reader{return n;}}class Other{}Box a;Reader alias;Other back;integer after;default{state_entry(){a=new Box();alias=a;llSleep(0.1);back=(Other)alias;after=1;}}
