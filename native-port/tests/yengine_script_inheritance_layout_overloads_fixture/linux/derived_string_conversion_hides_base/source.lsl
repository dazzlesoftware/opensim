YOption allowall;
class Base{public integer Pick(integer x){llSleep(0.1);return x+10;}}class Derived:Base{public integer Pick(string s){return 20;}}Derived a;integer before;integer result;integer after;default{state_entry(){a=new Derived();before=a.Pick("x");result=a.Pick(3);after=1;}}
