YOption allowall;
float[,,] a; float result; integer total; integer flat; integer dim; integer after;

default{state_entry(){a=new float[,,](2,2,2);a.Set(1,1,1,1.2345678901234567);result=a.Get(1,1,1);flat=a.Index(1,1,1);total=a.Length;dim=a.Length(2);llSleep(0.1);a[1,1,1]=1.2345678901234567;result=a[1,1,1];after=1;}}
