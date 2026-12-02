YOption allowall;
object foreign; integer[,] input; integer stage; integer result; integer after; object got; object backing; string kind;
default{state_entry(){llSleep(0.1);input=(integer[,])foreign;stage=1;kind=xmrTypeName((object)input);result=input.Index(1,1);after=1;}}
