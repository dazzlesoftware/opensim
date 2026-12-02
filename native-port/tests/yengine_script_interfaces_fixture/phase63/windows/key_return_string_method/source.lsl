YOption allowall;
interface Reader{key Read();}class Box:Reader{public string Read():Reader{llSleep(0.1);return "11111111-2222-3333-4444-555555555555";}}Box a;Reader alias;key result;integer after;default{state_entry(){a=new Box();alias=a;result=alias.Read();after=1;}}
