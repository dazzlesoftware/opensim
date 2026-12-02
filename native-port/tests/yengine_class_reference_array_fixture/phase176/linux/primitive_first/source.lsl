YOption allowall;
class Gadget {}
class Other {}
class Item {}
class Fourth {}
integer result;
integer Need(integer number, Gadget value) { return 1; }
default { state_entry() { result = Need(<1,2,3>, new Other()); } }
