# ORIGINAL direct class virtual key/string dispatch

Unchanged .NET8.0.34 both OS:four accepted sources eachOS,8 healthy pre-Invoke real Sleep captures+8 independent fresh imports. No native source edits/builds or native parity claim.

Base virtual Read(string) overridden Derived.Read(key) is compiler-accepted. Base-typed alias invocation casts actual class vtable delegate integer(key) to expected integer(string), faults exact InvalidCastException before either body: `Unable to cast object of type 'integer(key)' to type 'integer(string)'.` Reverse is symmetric. Counters baseCalls=derivedCalls=0, result=after=0 at fault in live/migrated/fresh paths. Matched key/key and string/string controls call Derived exactly once, result23, after1.

This deliberately differs from phase64 inherited INTERFACE cache. Class vtable delegate ABI follows effective method (Derived key); inherited interface table constructs effective method under declared interface mapping ABI (Base string), so that interface Invoke succeeds. Source method identity, effective class vtable delegate ABI, and interface declared mapping delegate ABI must remain separate. Do not apply interface cache type reconstruction semantics to ordinary virtual calls.

Pinned raw snapshots contain only default state_entry pre-Invoke frame. Original YOBJ records Base declaration/vslot and Derived effective source method/signature. Exact faults, before/after counters, full states and byte-equal crossOS snapshots/objects are verified and preserved.
