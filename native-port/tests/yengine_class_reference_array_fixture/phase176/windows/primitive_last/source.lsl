YOption allowall;
class Gadget {}
class Other {}
class Item {}
class Fourth {}
integer result;
integer Need(Gadget value, integer number) { return 1; }
default { state_entry() { result = Need(new Other(), <1,2,3>); } }
