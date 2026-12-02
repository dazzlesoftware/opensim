# Original inheritance evidence

Unchanged original .NET 8.0.34 on Windows and independent Linux Docker invocations. Six real Sleep captures plus six fresh-process snapshot imports; one no-Sleep case run normally twice per OS. Eight compile rejections (two cases across four process invocations). This is reference evidence, not native parity.

Sibling layout shares additive ancestor-family lanes: Base.n, Left.l, Right.r, Right.s. All three classes allocate four integer slots, including Base instances. Forward Derived declaration before Base is accepted; Base fields still precede Derived fields.

Derived own same-name method group hides Base overloads: Derived.Pick(string) accepts integer conversion and beats Base.Pick(integer). Derived.Pick(Leaf) makes integer calls reject with `illegal to cast from integer to Leaf`; no inherited fallback. The two-sleep probe captures Derived.Pick(string) twice: first source run resumes to the second capture, fresh import completes it.

The harness also calls unrelated xmrHashCode(null); its recorded direct_object_exception is an existing instrumentation control, not a script execution failure. Linux independent containers both report PID1; separate original invocations, not unequal PID numbers, establish process separation.

Initial exploratory observations remain separately preserved in ../script-class-inheritance-layout-overloads-phase53-reference. No active native sources or native builds were changed/run.
