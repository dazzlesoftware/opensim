YOption allowall;
interface Reader{string Read(key x);}class Box:Reader{public key Read(key x):Reader{return x;}}default{state_entry(){}}
