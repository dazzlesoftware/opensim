# Original virtual receiver and argument proof

Original-only proof: verification.json checks four sources on Windows/Linux,
eight actual production migration captures and eight fresh-process imports.
No native parity claim. Authoritative captures: windows-final2 and linux-final3;
fresh imports: windows-fresh2 and linux-fresh3. Linux dotnet is PID1 in separate
--rm containers, so container identity files prove distinct invocations; unlike
Windows, equal PID numbers do not identify the same process across containers.
All previous attempts remain in place. Attempt1 lacked the shared trace check;
attempt2 Linux capture/fresh did not record container IDs. No behavior failed.

All snapshots decode without delegate18 support. The captured typed receiver is
a script-class reference, not a serialized first-class delegate. Virtual callee
frames retain Derived.Step(integer) / Derived.Step().

Exact IL patterns from continuation resume label:
- Global explicit argument: Instance local; glblVars; iarSDTClObjs; original
  lane index; ldelem sdtclobj; sdtcVTable; slot0; ldelem delegate; cast to
  sdt$$anondel$integer(integer); load original saved int temp; callvirt Invoke(int).
- Local receiver with explicit argument: load original class local held;
  vtable/slot/delegate/cast; saved int temp; Invoke(int). `held` is restored
  via original CastClass2Class; its metadata target index must remain validated.
- Computed receiver: load saved class temp produced by Receiver(); same suffix;
  no argument or saved int temp argument; Invoke. This receiver is already
  evaluated before suspension and must map to one completed receiver expression
  journal entry. Do not execute Receiver() during frame import.

In computed_explicit_arg, original IL executes Arg(3), stores int tmp, then
Receiver(), stores class tmp. The shared trace is38 at capture and after both
same-live and imported resume: Arg appends3 then Receiver appends8. receivers=1
and trace38 survive all resume paths. Argument evaluation occurs BEFORE computed
receiver evaluation, despite receiver syntax appearing leftmost. n goes10->13
before Sleep, then15 after, result25. Zeroarg computed goes10->11->13,result23.

Proposed adapter extension: split the exact measured vtable/cast/Invoke suffix
from a validated receiver producer. Global producer retains original source
lane/name check; Local producer must resolve one original saved named local to
source receiver slot, class type and target index; computed producer must resolve
one saved class temp with exact unique defining source coordinate and definition
record before resume label to source receiver expression. Explicit argument
loads must resolve uniquely to retained typed original temps, with exact delegate
ABI and expression definition provenance. No branch/call may appear between the
producer, suffix, argument loads and Invoke. Reuse strict completed journal mapper;
reject ambiguity rather than replaying arguments/receivers. Preserve the existing
actual trusted descriptor slot to next raw/source Handler target checks.

Broader multiple/reference arguments, receiver rebinding during callee, nested
Sleep in arguments/receiver, virtual recursion and first-class delegate values
remain unproven. Current patch gates must not be loosened based on these sources
until their source/internal/persistent/original final-state tests are run.
