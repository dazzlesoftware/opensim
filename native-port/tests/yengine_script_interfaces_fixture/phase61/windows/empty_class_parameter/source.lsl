YOption allowall;
interface Empty{}class Box:Empty{}Empty Echo(Empty p){llSleep(0.1);return p;}Box a;Empty alias;Empty returned;integer after;default{state_entry(){a=new Box();alias=a;returned=Echo(alias);after=1;}}
