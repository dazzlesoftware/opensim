YOption allowall;
interface Reader{integer Read();}class Base:Reader{public virtual integer Read():Reader{return 1;}}class Derived:Base{public override integer Read(){return 2;}}Derived a;Reader alias;default{state_entry(){a=new Derived();alias=(Reader)a;}}
