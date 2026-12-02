YOption allowall;
object foreign; object[,,] input; integer stage; integer result; integer after; object got; object backing; string kind;
default{state_entry(){llSleep(0.1);input=(object[,,])foreign;stage=1;kind=xmrTypeName((object)input);got=input.Get(1,1,1);after=1;}}
