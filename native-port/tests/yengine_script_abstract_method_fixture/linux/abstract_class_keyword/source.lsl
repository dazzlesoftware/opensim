YOption allowall;
abstract class Base{public abstract integer Read();}class Derived:Base{public override integer Read(){llSleep(0.1);return 12;}}Base alias;integer result;integer after;default{state_entry(){alias=new Derived();result=alias.Read();after=1;}}
