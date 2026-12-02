YOption allowall;
class Gadget { public integer Read() { return 5; } }
class Other { public integer Read() { return 6; } }
Gadget[] values;
Other wrong;
default { state_entry() {
    values = new Gadget[](1);
    wrong = new Other();
    values[0] = wrong;
} }
