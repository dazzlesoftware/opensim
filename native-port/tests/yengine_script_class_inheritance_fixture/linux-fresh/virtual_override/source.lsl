YOption allowall;
class Base{public integer n=3;public virtual integer Read(){return n+1;}}class Derived:Base{public override integer Read(){return n+10;}}Derived a;Base alias;integer before;integer result;integer after;default{state_entry(){a=new Derived();alias=a;before=alias.Read();llSleep(0.1);result=alias.Read()+a.Read();after=1;}}
