YOption allowall;
interface Reader{integer Read();}class Base:Reader{public virtual integer Read():Reader{return 1;}}class Derived:Base{public override integer Read(){return 2;}}Derived a;Base baseAlias;Reader alias;integer result;integer after;default{state_entry(){a=new Derived();baseAlias=a;llSleep(0.1);alias=baseAlias;result=alias.Read();after=1;}}
