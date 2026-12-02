YOption allowall;
class Gadget {}
class Other {}
class Item {}
class Fourth {}
integer result;
integer Need(Item[] values, Gadget value) { return 1; }
default { state_entry() { result = Need(new Other(), new Other()); } }
