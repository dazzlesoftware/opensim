YOption allowall;
class Base{public integer n=10;public virtual integer Step(){return n;}}class Derived:Base{public override integer Step(){n+=1;llSleep(0.1);n+=2;return n+10;}}Derived a;Base alias;integer result;integer after;default{state_entry(){a=new Derived();alias=a;result=alias.Step();after=1;}}
