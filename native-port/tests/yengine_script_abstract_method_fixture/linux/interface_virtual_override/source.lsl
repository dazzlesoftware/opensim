YOption allowall;
interface Reader{integer Read();}class Base:Reader{public virtual integer Read():Reader{return 1;}}class Derived:Base{public override integer Read(){llSleep(0.1);return 22;}}Derived a;Reader alias;integer result;integer after;default{state_entry(){a=new Derived();alias=a;result=alias.Read();after=1;}}
