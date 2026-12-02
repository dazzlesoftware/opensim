YOption allowall;
integer[] a;integer[] b;integer[] olda;integer[] oldb;integer result;integer after;integer calls;integer order;integer Count(){calls++;order=order*10+2;a=new integer[](1);a[0]=20;b=new integer[](1);b[0]=30;llSleep(0.1);return 1;}default{state_entry(){a=new integer[](1);a[0]=10;b=new integer[](1);b[0]=0;olda=a;oldb=b;xmrArrayCopy(a,0,b,0,Count());result=b[0];after=1;}}
