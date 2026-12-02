YOption allowall;
interface Reader{integer Read();}interface Writer{integer Write();}class Box:Reader,Writer{public integer Read():Reader{return 3;}public integer Write():Writer{return 4;}}Box a;Box back;Reader reader;object boxed;integer after;default{state_entry(){a=new Box();reader=a;boxed=reader;llSleep(0.1);back=(Box)boxed;after=1;}}
