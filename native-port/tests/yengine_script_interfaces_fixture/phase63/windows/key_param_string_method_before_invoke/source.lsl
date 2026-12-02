YOption allowall;
interface Reader{integer Read(key p);}class Box:Reader{public integer Read(string p):Reader{llSleep(0.1);return 23;}}Box a;Reader alias;integer result;integer after;default{state_entry(){a=new Box();alias=a;llSleep(0.1);result=alias.Read("11111111-2222-3333-4444-555555555555");after=1;}}
