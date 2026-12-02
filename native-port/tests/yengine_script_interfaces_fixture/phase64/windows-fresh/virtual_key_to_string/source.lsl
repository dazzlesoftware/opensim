YOption allowall;
interface Reader{integer Read(key x);}class Base:Reader{public virtual integer Read(key x):Reader{return 1;}}class Derived:Base{public override integer Read(string x){llSleep(0.1);return 23;}}Derived a;Base view;Reader alias;integer result;integer after;default{state_entry(){a=new Derived();view=a;alias=view;result=alias.Read("11111111-2222-3333-4444-555555555555");after=1;}}
