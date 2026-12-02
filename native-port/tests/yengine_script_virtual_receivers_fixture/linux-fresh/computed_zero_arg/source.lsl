YOption allowall;
integer receivers;class Base{public integer n=10;public virtual integer Step(){return n;}}class Derived:Base{public override integer Step(){n+=1;llSleep(0.1);n+=2;return n+10;}}Derived a;Base alias;integer result;integer after;Base Receiver(){receivers++;return alias;}default{state_entry(){a=new Derived();alias=a;result=Receiver().Step();after=1;}}
