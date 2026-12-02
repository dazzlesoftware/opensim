YOption allowall;
class Base{public integer Pick(integer x){return x+10;}}class Derived:Base{public integer Pick(string s){llSleep(0.1);return 20;}}Derived a;integer before;integer result;integer after;default{state_entry(){a=new Derived();before=a.Pick(3);result=a.Pick("x");after=1;}}
