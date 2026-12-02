YOption allowall;
interface Reader{integer Read();}class Base:Reader{public virtual integer Read():Reader{return 1;}}class Derived:Base{public override integer Read(){return 2;}}Derived a;object boxed;Reader alias;integer after;default{state_entry(){a=new Derived();boxed=a;llSleep(0.1);alias=(Reader)boxed;after=1;}}
