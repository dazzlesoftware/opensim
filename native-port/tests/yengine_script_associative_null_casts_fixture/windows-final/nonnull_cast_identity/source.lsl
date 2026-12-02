YOption allowall;
array a;array alias;object input;integer result;integer after;
default{state_entry(){a["x"]=7;input=(object)a;alias=(array)input;llSleep(0.1);result=((object)a==(object)alias);after=1;}}
