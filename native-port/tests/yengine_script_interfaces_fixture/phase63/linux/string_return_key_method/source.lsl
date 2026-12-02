YOption allowall;
interface Reader{string Read();}class Box:Reader{public key Read():Reader{llSleep(0.1);return ((key)"11111111-2222-3333-4444-555555555555");}}Box a;Reader alias;string result;integer after;default{state_entry(){a=new Box();alias=a;result=alias.Read();after=1;}}
