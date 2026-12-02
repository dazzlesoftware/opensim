YOption allowall;
class Base{public integer n=3;public abstract integer Read();}class Derived:Base{public override integer Read(){n+=1;llSleep(0.1);return n+10;}}Derived a;Base alias;integer result;integer after;default{state_entry(){a=new Derived();alias=a;result=alias.Read();after=1;}}
