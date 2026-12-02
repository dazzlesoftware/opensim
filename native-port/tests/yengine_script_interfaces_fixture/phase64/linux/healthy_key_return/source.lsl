YOption allowall;
interface Reader{key Read(key x);}class Box:Reader{public key Read(key x):Reader{llSleep(0.1);return x;}}Box a;Reader alias;key result;integer after;default{state_entry(){a=new Box();alias=a;result=alias.Read("11111111-2222-3333-4444-555555555555");after=1;}}
