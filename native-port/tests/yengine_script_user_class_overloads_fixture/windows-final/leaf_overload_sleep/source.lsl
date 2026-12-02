YOption allowall;
integer trace; integer calls; integer after;
class Leaf{public integer number;}class Branch{public integer number;}class Box{public integer Pick(Leaf n){trace=trace*10+5;calls++;llSleep(0.1);return n.number+50;}public integer Pick(Branch n){trace=trace*10+6;calls++;return n.number+60;}} Box a;Leaf leaf;Branch branch;integer leaf_result;integer branch_result;
default{state_entry(){a=new Box();leaf=new Leaf();branch=new Branch();leaf.number=5;branch.number=6;branch_result=a.Pick(branch);leaf_result=a.Pick(leaf);after=1;}}
