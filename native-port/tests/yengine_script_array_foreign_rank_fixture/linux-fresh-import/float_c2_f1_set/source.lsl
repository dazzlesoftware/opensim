YOption allowall;
object foreign; float[,] input; integer stage; integer result; integer after; object got; object backing; string kind;
default{state_entry(){llSleep(0.1);input=(float[,])foreign;stage=1;kind=xmrTypeName((object)input);input.Set(1,1,42.5);after=1;}}
