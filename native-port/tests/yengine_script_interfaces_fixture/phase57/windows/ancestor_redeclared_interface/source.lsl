YOption allowall;
interface Reader{integer Read();}class Base:Reader{public virtual integer Read():Reader{return 1;}}class Derived:Base,Reader{public override integer Read():Reader{return 2;}}Derived a;Reader alias;integer result;integer after;default{state_entry(){a=new Derived();alias=a;llSleep(0.1);result=alias.Read();after=1;}}
