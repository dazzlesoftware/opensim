YOption allowall;
class Gadget {}
class Other {}
class Item {}
class Fourth {}
integer result;
integer Need(Item first, Gadget second) { return 1; }
default { state_entry() { result = Need(new Fourth(), new Other()); } }
