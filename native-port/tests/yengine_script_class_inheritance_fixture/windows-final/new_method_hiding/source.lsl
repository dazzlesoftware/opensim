YOption allowall;
class Base{public integer Read(){return 1;}}class Derived:Base{public new integer Read(){return 2;}}Derived a;Base alias;integer before;integer result;integer after;default{state_entry(){a=new Derived();alias=a;before=alias.Read()*10+a.Read();llSleep(0.1);result=alias.Read()*10+a.Read();after=1;}}
