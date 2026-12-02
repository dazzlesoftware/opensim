YOption allowall;
array a;array b;array old;integer calls;integer order;integer result;integer old_result;integer b_result;integer after;object index_result;
array Receiver(){calls++;order=order*10+1;return a;} string Key(){calls++;order=order*10+2;return "x";} integer Right(){calls++;order=order*10+3;a=b;llSleep(0.1);return 7;} integer Arg(){calls++;order=order*10+2;a=b;llSleep(0.1);return 0;} string RebindKey(){calls++;order=order*10+2;a=b;llSleep(0.1);return "x";}
default{state_entry(){a["x"]=10;b["x"]=100;old=a;index_result=Receiver()[RebindKey()]; result=(integer)a["x"];old_result=(integer)old["x"];b_result=(integer)b["x"];after=1;}}
