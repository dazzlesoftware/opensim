# Windows/Linux parity estimate — 27 November 2026

Full observable Windows/Linux parity, including original optional modules/providers and interoperability; macOS/ARM64 excluded. Equivalent native implementation allowed; no identical internal C# machinery requirement.

Low-to-moderate: contract-family review complete, many inner bodies and runtime matrices still open; no calibrated whole-project velocity.

All original task IDs have one budget row. Absorbed rows retain explicit budget-owner references; acceptance obligations remain in the domain reports. Cross-platform focused tests are included once. FINAL adds only cross-feature package acceptance.

| Work package | Low | Planning center | High |
|---|---:|---:|---:|
| Scripting and VM | 60 | 108.0 | 165 |
| Physics and vehicles | 45.5 | 87.0 | 129 |
| Scene, terrain and viewer | 66 | 121.5 | 187 |
| Services and databases | 47.5 | 77.5 | 109 |
| Archives and rendering | 39 | 66.5 | 101 |
| Optional communications | 48 | 104 | 209 |
| Operations and framework | 28.5 | 67.0 | 143 |
| Final integration | 10 | 20 | 35 |

Raw allowances: [377, 715.5, 1187]. Reconciled effort including final integration: [344.5, 651.5, 1078] productive engineer-days.

These are judgment allowances, not calibrated throughput or statistical confidence intervals.

1 effective contributor(s): [68.9, 130.3, 215.6] working weeks; weekday-only finish scenarios ['2028-03-24', '2029-05-29', '2031-01-15']. Assumes sustained staffing from 27 November 2026; excludes holidays/waits. Not a delivery promise.
2 effective contributor(s): [35.5, 67.2, 111.3] working weeks; weekday-only finish scenarios ['2027-08-04', '2028-03-13', '2029-01-16']. Assumes sustained staffing from 27 November 2026; excludes holidays/waits. Not a delivery promise.
3 effective contributor(s): [24.3, 46.1, 76.5] working weeks; weekday-only finish scenarios ['2027-05-18', '2027-10-18', '2028-05-17']. Assumes sustained staffing from 27 November 2026; excludes holidays/waits. Not a delivery promise.

## Overlap decisions

- R-API: [10, 17.5, 25] -> [6, 11, 17]. API row retains guards, conversion, call/result and side-effect matrices; vehicle state/rays/renderers/group backends are budgeted once by named owners. Owners: R-API, scene-vehicle-state, scene-physics-ray-query, R-TEXTURE, GROUPSV2, XMLRPCGROUPS.
- R-ARRAYS: [10, 17.5, 25] -> [6, 12, 20]. Credits phase41 element types, phase42 foreign ranks and phase43 accessor evaluation. Remaining associative arrays, ownership/identity, general layouts and persistence retain budget; unverified class draft receives no completion credit. Owners: R-ARRAYS.
- R-MONITOR: [2, 3.5, 5] -> [1, 2, 3]. Retain monitorstats XML routes/report/deadlock integration. Shared stats lifecycle/watchdog/console owned by MONITORING. Owners: R-MONITOR, MONITORING.
- R-HOOKS: [1, 2.0, 3] -> [0.5, 1, 2]. Loader/lifecycle owned by NATIVE-MODULES; retain example move/DynAttrs callback and alert behavior. Owners: R-HOOKS, NATIVE-MODULES.
- V01: [6, 10.0, 14] -> [3, 5, 8]. Retain existing endpoint/connector interoperability matrix; new-feature happy/error paths already included in S rows are not repeated. Owners: V01, S01, S02, S03, S04, S05, S06, S08, S09, S12, S13.
- V02: [4, 6.5, 9] -> [2, 4, 6]. Retain existing SQLite/schema/historical migration matrix; newly exposed SQL provider matrices included in S03. Owners: V02, S03.
- V03: [4, 6.5, 9] -> [2, 4, 6]. Retain generic HTTP/UDP cancellation/throttle/auth/range contracts; websocket and specific packet tests owned by S10/S11. Owners: V03, S10, S11.
- scene-ode-abi: [1, 2.0, 3] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: scene-ubode-controller, scene-bullet-backend, scene-basic-backend, scene-pos-backend.
- scene-physics-contracts: [1, 1.5, 2] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: scene-vehicle-state, scene-physics-ray-query, scene-meshing, scene-ubode-controller.
- scene-asset-transfer-and-agent: [2, 3.5, 5] -> [1, 2, 3]. Retain scene subscription/cleanup boundary; transfer state and live packet contracts owned by R-TRANSFER and S11. Owners: scene-asset-transfer-and-agent, R-TRANSFER, S11.
- scene-avatar-modules: [3, 6.5, 10] -> [1, 3, 5]. Retain chat/combat/dialog/gesture/god scene hooks; NPC, groups and name/search internals owned by named feature rows. Owners: scene-avatar-modules, NPC, GROUPSV2, R-NAMES.
- AUTOBACKUP: [3, 6, 12] -> [1, 2, 4]. Archive serialization owned by R-OAR; retain scheduler, retention, config and failure/restart integration. Owners: AUTOBACKUP, R-OAR.
- WEBSOCKET: [2, 4, 8] -> [0.5, 1, 2]. S10 owns upgrade/framing/transport; retain optional echo module registration and cleanup. Owners: WEBSOCKET, S10.
- AVATARCOMMANDS: [2, 5, 10] -> [1, 2, 4]. Retain command parsing/access/output; no duplicate avatar/NPC implementation. Owners: AVATARCOMMANDS, NPC, scene-avatar-modules.
- PHYSICSCOMMANDS: [1, 3, 6] -> [0.5, 1, 2]. Retain command parsing/selection/errors; backend implementation/testing belongs to physics rows. Owners: PHYSICSCOMMANDS, scene-ubode-controller.
- F-MODELS: [3, 7, 14] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: scene-scene-objects, S11, V01, R-VM, R-ARRAYS.
- F-CAPS: [2, 5, 10] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: S01, R-INVENTORY, UI.
- F-COLLECTIONS: [2, 5, 10] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: R-THROTTLE, S02, S12, S13, V03, R-VM.
- F-CONSOLE: [2, 5, 10] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: TOOLS, DIAGNOSTICS, SCENECOMMANDS, MONITORING.
- F-CONFIG: [2, 5, 10] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: NATIVE-MODULES, READY, REMOTEADMIN, TOOLS.
- F-ARCHIVES: [2, 4, 9] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: R-OAR, R-IAR.
- F-NETUTIL: [2, 5, 10] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: V03, R-IO, S04, S05, S06, S10.
- F-INTERFACES: [1, 3, 7] -> [0, 0, 0]. Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report. Owners: NATIVE-MODULES, R-MOD, R-HOOKS.

## Every task budget

- R-OAR (Archives and rendering): [12, 18.5, 25]. OAR archive entrypoints and interoperable region tar pipeline
- R-IAR (Archives and rendering): [8, 13.0, 18]. IAR archive entrypoints and inventory tar pipeline
- R-LIGHTSHARE (Scripting and VM): [3, 5.0, 7]. Four LightShare script entrypoints
- R-MOD (Scripting and VM): [5, 8.5, 12]. Nine MOD calls and module command registration
- R-API (Scripting and VM): [6, 11, 17]. LSL/OSSL observable behavior
- R-EVENTS (Scripting and VM): [2, 3.5, 5]. money, path_update and region_cross event acceptance
- R-LANGUAGE (Scripting and VM): [20, 32.5, 45]. YEngine classes, interfaces, delegates and exceptions
- R-ARRAYS (Scripting and VM): [6, 12, 20]. Associative and general array contracts
- R-VM (Scripting and VM): [7, 12.5, 18]. VM lifecycle, heap and recovery matrices
- R-TEXTURE (Archives and rendering): [8, 13.0, 18]. Dynamic texture producers and renderer registration
- R-TRANSFER (Scene, terrain and viewer): [5, 8.5, 12]. Entity transfer and hypergrid lifecycle
- R-MONITOR (Operations and framework): [1, 2, 3]. Monitor XML routes, lifecycle and alerts
- R-THROTTLE (Operations and framework): [1, 2.0, 3]. Service throttle bounds and shutdown
- R-INVENTORY (Scene, terrain and viewer): [3, 5.0, 7]. Inventory access and library wrapper semantics
- R-NAMES (Scene, terrain and viewer): [2, 4.0, 6]. User management and search cache semantics
- R-IO (Scripting and VM): [4, 7.0, 10]. Script asynchronous I/O and world communication
- R-HOOKS (Operations and framework): [0.5, 1, 2]. Native example and extension hooks
- R-TESTS (Operations and framework): [0, 0.0, 0]. Legacy tests and replacement implementation machinery
- S01 (Scene, terrain and viewer): [9, 14.5, 20]. Bind ten original viewer capabilities and implement their observable contracts
- S02 (Services and databases): [2, 3.0, 4]. Restore region remote-account wrapper cache/write policy
- S03 (Services and databases): [15, 25.0, 35]. Expose original non-SQLite provider configurations
- S04 (Services and databases): [3, 4.5, 6]. Restore legacy REST inventory inbound adapter
- S05 (Services and databases): [5, 7.5, 10]. Restore selectable OpenID provider HTTP service
- S06 (Services and databases): [1, 2.0, 3]. Restore authorization service connector/endpoint selection
- S07 (Archives and rendering): [4, 6.0, 8]. Restore grid MapImageService multiresolution tile service
- S08 (Services and databases): [4, 6.0, 8]. Implement HGSuitcaseInventoryService policy and bind login callback
- S09 (Services and databases): [3, 4.5, 6]. Restore legacy XAssetService selection/chained migration
- S10 (Services and databases): [3, 4.5, 6]. Implement actual WebSocket upgrade/frame handler in native host
- S11 (Scene, terrain and viewer): [7, 11.5, 16]. Complete LLClientView packet sender/dispatch matrix
- S12 (Services and databases): [2, 3.5, 5]. Restore region grid wrapper lookup/cache policy
- S13 (Services and databases): [2, 3.0, 4]. Verify region remote inventory wrapper refusals and HG cache contracts
- V01 (Services and databases): [3, 5, 8]. Run complete service connector/endpoint interoperability matrix
- V02 (Services and databases): [2, 4, 6]. Verify SQLite migrations and represented SQL stores against managed databases
- V03 (Services and databases): [2, 4, 6]. Verify HTTP/UDP infrastructure observable contracts
- scene-legacy-tests (Operations and framework): [0, 0.0, 0]. legacy-tests
- scene-bullet-backend (Physics and vehicles): [20, 42.5, 65]. bullet-backend
- scene-basic-backend (Physics and vehicles): [1, 2.0, 3]. basic-backend
- scene-pos-backend (Physics and vehicles): [1, 2.0, 3]. pos-backend
- scene-vehicle-state (Physics and vehicles): [12, 20.0, 28]. vehicle-state
- scene-ode-abi (Physics and vehicles): [0, 0, 0]. ode-abi
- scene-ubode-controller (Physics and vehicles): [5, 8.5, 12]. ubode-controller
- scene-meshing (Physics and vehicles): [3, 5.5, 8]. meshing
- scene-physics-contracts (Physics and vehicles): [0, 0, 0]. physics-contracts
- scene-keyframed-motion (Scene, terrain and viewer): [2, 3.5, 5]. keyframed-motion
- scene-terrain-formats (Scene, terrain and viewer): [3, 5.5, 8]. terrain-formats
- scene-terrain (Scene, terrain and viewer): [2, 3.5, 5]. terrain
- scene-attachments (Scene, terrain and viewer): [2, 4.0, 6]. attachments
- scene-appearance (Scene, terrain and viewer): [2, 3.5, 5]. appearance
- scene-avatar-animation (Scene, terrain and viewer): [2, 3.5, 5]. avatar-animation
- scene-land-estates (Scene, terrain and viewer): [3, 5.5, 8]. land-estates
- scene-environment (Scene, terrain and viewer): [2, 3.5, 5]. environment
- scene-maps (Scene, terrain and viewer): [2, 3.5, 5]. maps
- scene-wind (Scene, terrain and viewer): [1, 2.0, 3]. wind
- scene-vegetation (Scene, terrain and viewer): [1, 1.5, 2]. vegetation
- scene-asset-transfer-and-agent (Scene, terrain and viewer): [1, 2, 3]. asset-transfer-and-agent
- scene-avatar-modules (Scene, terrain and viewer): [1, 3, 5]. avatar-modules
- scene-scene-objects (Scene, terrain and viewer): [6, 10.5, 15]. scene-objects
- scene-physics-ray-query (Physics and vehicles): [3, 5.5, 8]. None
- IRCSTACK (Optional communications): [6, 12, 22]. IRC listener/client stack
- IRCBRIDGE (Optional communications): [4, 8, 16]. IRC chat bridge
- CONCIERGE (Optional communications): [2, 4, 8]. Concierge/broker welcomes
- ETCD (Optional communications): [2, 4, 7]. Etcd module
- JSONSTORE (Scripting and VM): [5, 12, 22]. JsonStore script objects
- UI (Scene, terrain and viewer): [3, 6, 12]. Viewer feature add-ons
- AUTOBACKUP (Archives and rendering): [1, 2, 4]. Scheduled archive backups
- TREES (Archives and rendering): [3, 7, 14]. Tree population growth
- WORLDVIEW (Archives and rendering): [3, 7, 14]. Arbitrary viewpoint JPEG endpoint
- WEBSTATS (Operations and framework): [3, 7, 14]. Session statistics web UI
- WEBSOCKET (Services and databases): [0.5, 1, 2]. WebSocket echo example
- VIVOX (Optional communications): [4, 8, 18]. Vivox voice provider
- WEBRTC (Optional communications): [7, 16, 32]. Janus WebRTC voice
- FREESWITCH (Optional communications): [2, 5, 10]. FreeSwitch voice
- SNAPSHOT (Optional communications): [2, 4, 8]. DataSnapshot
- MATERIALS (Scene, terrain and viewer): [2, 5, 10]. Materials
- PRIMLIMITS (Scene, terrain and viewer): [1, 3, 6]. Prim limits
- NPC (Scene, terrain and viewer): [3, 7, 14]. NPC adapters/module
- MONEY (Optional communications): [3, 7, 16]. Sample money provider
- GROUPSV2 (Optional communications): [8, 18, 35]. Groups V2/HG
- XMLRPCGROUPS (Optional communications): [6, 14, 28]. Legacy XML-RPC groups
- OFFLINE (Optional communications): [2, 4, 9]. Offline IM
- DIAGNOSTICS (Operations and framework): [2, 4, 8]. LLUDP/J2K diagnostic commands
- AVATARCOMMANDS (Scene, terrain and viewer): [1, 2, 4]. Avatar diagnostic commands
- SCENECOMMANDS (Operations and framework): [1, 2, 5]. Scene debug commands
- READY (Operations and framework): [1, 3, 6]. Region readiness notifications
- ROUTER (Scripting and VM): [2, 4, 9]. Script XML-RPC router
- PHYSICSCOMMANDS (Physics and vehicles): [0.5, 1, 2]. Physics parameter commands
- NATIVE-MODULES (Operations and framework): [5, 12, 25]. Native module/plugin lifecycle
- MONITORING (Operations and framework): [3, 7, 14]. Stats/watchdog administration
- REMOTEADMIN (Operations and framework): [4, 9, 20]. RemoteAdmin XML-RPC
- TOOLS (Operations and framework): [3, 7, 16]. Operator tools/standalone console client
- VALIDATION (Operations and framework): [2, 6, 15]. Legacy validation/build/dependency replacement
- F-MODELS (Operations and framework): [0, 0, 0]. Native state, wire and persistence models
- F-CAPS (Operations and framework): [0, 0, 0]. Capability model and fetch/upload surfaces
- F-COLLECTIONS (Operations and framework): [0, 0, 0]. Native collection/cache/queue replacement contracts
- F-CONSOLE (Operations and framework): [0, 0, 0]. Console contracts and formatting/logging
- F-CONFIG (Operations and framework): [0, 0, 0]. Configuration and application bootstrap
- F-ARCHIVES (Archives and rendering): [0, 0, 0]. Archive/serialization boundary dependency
- F-NETUTIL (Operations and framework): [0, 0, 0]. HTTP/network utility consumption
- F-SCALARUTIL (Operations and framework): [2, 5, 12]. Scalar/codec/path/time/crypto helpers
- F-INTERFACES (Operations and framework): [0, 0, 0]. Feature interfaces/callback ownership contracts
- FINAL (Final integration): [10, 20, 35]. Clean Windows/Linux packages, fresh-account two-viewer sessions, build/edit/save/restart, managed-grid interoperability and regression repair

## Limits and completion gates

- Bounds are planning scenarios, not statistical confidence intervals or guarantees.
- No conversion from AI wall-clock hours to human engineer-days has been validated.
- Unbounded external service access/credentials waiting cannot be assigned a reliable finish date.
- Discovery repairs included within task upper allowances; a newly found feature outside those contracts requires forecast revision.
- Every retained task acceptance in original domain reports passes on Windows/Linux.
- Optional/provider services tested against real available peers, not only fake transports.
- Fresh accounts, clothing, simultaneous avatars, movement, build/edit, saves and restart pass in packaged builds.
- No unresolved behavior gap waived to declare full parity.
