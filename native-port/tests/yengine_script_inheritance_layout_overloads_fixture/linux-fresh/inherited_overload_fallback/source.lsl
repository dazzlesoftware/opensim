YOption allowall;
class Leaf{}class Base{public integer Pick(integer x){llSleep(0.1);return x+10;}}class Derived:Base{public integer Pick(Leaf leaf){return 20;}}Derived a;Leaf leaf;integer before;integer result;integer after;default{state_entry(){a=new Derived();leaf=new Leaf();before=a.Pick(leaf);result=a.Pick(3);after=1;}}
