# openbf42-server

OpenBF42 is building a Linux-first dedicated server for Battlefield 1942. Today an operator can run a legacy instance with its original engine, run LuccaWulf’s BF42Radio relay alongside it, and build a native headless tool that reads original maps and executes OpenBF42 mod API v1 scripts.

| Entry point | Current behavior |
| --- | --- |
| `prepare-neo` | Creates a Linux BF1942 instance with DC Neo Conquest maps and a matching client equipment archive for the classic engine. |
| `base` | Starts the operator’s installed Linux dedicated server. That process owns the game socket, original mods, admission, simulation and map rotation. |
| `bf42radiod` | Optional BF42Radio v9 service for players with a compatible radio client. Runs independently of either engine and can be restarted during a game. |
| `round` | Opens original archives, resolves the selected mod and its dependencies, runs the Conquest setup scripts with the dedicated-server role, and prints opening tickets and control-point count. Exits after setup. |
| `input-host` | Runs the native 30 Hz player-input loop for local transport testing. Each peer has an independent input queue. |
| `mod-digest` | Computes the selected v1 package’s script fingerprint without evaluating JavaScript. |
| `mod` | Loads the selected v1 manifest in JavaScriptCore. Lists exported gameplay hooks, fingerprints the ordered scripts and can invoke a hook with supplied event fields. Exits after the check. |

**Multiplayer status.** Base gameplay currently requires the original server executable. The native build has no playable network match yet. Running an enhanced round will require authoritative simulation, a negotiated client connection, replicated state, correction and a matching OpenBF42 client. A legacy client can play base games using the matching original game data or classic mod.

## Anti-cheat design and release criteria

The native server owns game time and gameplay outcomes. A player submits controls for the actor bound to their connection. The server must resolve movement, equipment, targeting, damage, captures and score from its own world state. A public enhanced-mode release requires enforcement in the live join and simulation paths and compatibility testing under loss and reconnection. The current implementation covers the input queue and operator approval of server-side mod scripts.

| Boundary | Current implementation | Required for playable enhanced multiplayer |
| --- | --- | --- |
| Input and time | A server tick consumes at most one action per connection. Duplicate and late samples have no additional effect. A missing sample produces neutral controls. | Bind the queue to an admitted player and the current map/life. Feed its controls into authoritative actors. Test delayed, reordered and lost traffic with actual clients. |
| Mod identity | A launch can require a trusted SHA-256 digest before evaluating any script. | Negotiate the required mod, API, content and state schema before deployment. A client-reported hash can identify a compatibility mismatch. Gameplay decisions still require server verification. |
| Gameplay and visibility | The native build reads map rules and authored mod hooks. | Recompute interaction eligibility, cooldowns, line of sight and resulting state in the server simulation. Limit replication of non-visible information where game rules permit. |
| Evidence and enforcement | The local input host counts discarded and consumed inputs per temporary session. | Record server tick, rule, decision and relevant world state for review. Reject impossible actions immediately. Distinguish network jitter and build mismatches from evidence of cheating before imposing player sanctions. |

Base mode runs the supplied legacy engine. Its own content-check policy governs stock clients. The v1.61 distribution documents `game.serverContentCheck` values 0 (allow all), 1 (default content) and 2 (operator-approved CRCs) in its content-check readme. Validate a chosen policy against the intended client builds and classic mods. The native input and script checks currently operate outside that process.

## Native input host

Run `bin/openbf42-server input-host` for local integration work. It binds an ephemeral TCP port on IPv4 loopback and prints `input_port=PORT`. Each local connection represents one test player with its own sequence window starting at zero. This development transport carries the original action-manager bodies. The production game's UDP join protocol, authentication, world replication and player simulation remain separate work.

A body begins with a 4-bit count. A nonempty body adds a signed 32-bit starting sequence. Each sample carries six 12-bit axes and a 32-bit button word and takes the next consecutive sequence number. These fields were checked against `PlayerActionManager::processReceivedPacket` (0x081484e0) and `PlayerAction::readFromStream` (0x081486f0) in the original Linux i386 executable with SHA-256 `6b90d1cc7bf6036b882d57b245e413e19663fa1c4eecc0639a1115000ff02b7c`.

The native host accepts up to three samples per body, matching the published OpenBF42 client's overlapping sends. The local stream pads the end of each body to a byte boundary. The shared native decoder also accepts an unaligned manager inside a bitstream and preserves the following bits. Only a successfully decoded block changes the player's queue. The first accepted copy of a given sequence wins.

The host advances on a monotonic 30 Hz clock. Eight pending sequence slots per peer allow for jitter and reordering. During a gap the server releases controls. Following an outage, elapsed neutral ticks can retire missing sequence numbers. An input burst cannot accelerate the player. On a timing stall the host drops missed scheduling deadlines. These are native scheduling choices; their gameplay tolerances still need real-client playtests.

A connected tester receives `action TICK SEQUENCE AXIS0 ... AXIS5 BUTTONS` for each consumed action and `neutral TICK` on transition to neutral. The axes use the original server conversion in hundredths. Replies describe only that connection. Disconnecting discards its pending input. Up to 32 local peers are serviced with bounded per-tick reads and bounded output buffers. On disconnect, stderr records aggregate input counts and a reason, without recording player controls. No player penalties are assigned by this test host.

## Run the DC Neo Conquest playtest server

The Linux 1.61 dedicated process starts both Desert Shield maps and advertises a 32-slot Neo Conquest game. OpenBF42 build 229 currently receives disconnect code `0x1b` before deployment on Neo. The same client completed two infantry lives on stock Wake. Local Neo co-op on the Mac exercised mortar pickup and redeployment. A dedicated Neo round with two players, a capture and a map change still needs verification.

Use an x86 Linux machine with 32-bit ELF support for the dedicated game process. Instance preparation also runs on macOS and ARM64 Linux. Supply a BF1942 1.61 dedicated distribution, DC 0.7, DC Final, and DC Neo 0.8. The data directory should contain `Mods/DesertCombat`, `Mods/DC_Final`, and `Mods/DC_Neo`. Use your installed map importer first if you want the separate Desert Shield Huey map.

```sh
bin/openbf42-server prepare-neo /srv/bf1942-1.61 /srv/battlefield/Data /srv/openbf42/neo \
    --map DC_DesertShield --map DC_Neo_DesertShield_Huey
/srv/openbf42/neo/start-neo
```

Omit the second `--map` for a standard Desert Shield rotation. Build the tools with `make` or use the packaged Linux binaries. The output directory must be new. Preparation copies the dedicated base data and DC dependency archives, checks each selected map, and writes the map rotation. With `--require-digest SHA256`, an operator can pin the approved mod scripts.

If you have the Desert Combat 0.7 and DC Final Linux server distributions, pass `--dedicated-mods DIRECTORY` pointing to the parent of their extracted `desertcombat` and `dc_final` folders. Using those archives reduced the local two-map installation from 2.0 GiB to 575 MiB. Players use the full client mod distributions. The game executable and all generated game assets stay in the operator's private installation.

The default preserves the operator's content policy. Supply `--approved-content /path/to/contentCrc32.con` to enable BF1942's policy 2 and install trusted DC Neo Conquest records for every map in the rotation. Generate those records from the matching private client data using the procedure in the dedicated distribution's content-check readme. The local playtest reproduced the shipped Wake and Stalingrad reference values offline and tested both Neo maps with policy 2. The executable-checksum rejection persisted.

Each player needs BF1942, the three matching DC mods, and the same generated maps. Copy the generated `objects.rfa` into the player's private `Data/Mods/DC_Neo/Archives/` directory. If you selected the Huey map, also copy its prepared RFA to the corresponding `Archives/Bf1942/Levels/` directory. The preparer prints the relative map path and equipment SHA-256. It supplies the classic base-game archive metadata for the equipment and the 0.8 importer's private Huey map. Use a clean Neo 0.8 overlay during preparation.

For a join test, activate Desert Combat Neo, open Multiplayer, and connect directly to the host's IPv4 address and game port (UDP 14567 by default). The instance uses LAN mode by default and accepts `--bind`, `--port`, and `--internet` at preparation. Settings live under `mods/bf1942/settings`.

The classic engine owns joins, actors, combat, flags and tickets. The preparer evaluates Neo's `equipmentTemplates` hook, translates the mounted mortar launch speed and the projectile's gravity, lifetime and end-effect flags to original engine declarations, and writes a private RFA for both peers. Neo's published rules produce a launch speed of 61, a gravity modifier of 0.6 and a ten-second shell lifetime. Native server-side enforcement of timed missile locks, homing, pickup/redeployment and scripted flight requires live gameplay hooks. Players on the classic host receive the engine's own behavior for those mechanics. This mode uses the legacy engine's content checks. The native 30 Hz input policy belongs to the separate input host.

## Run a legacy instance

On an x86 Linux host that supports 32-bit x86 executables, give the launcher an existing BF1942 Linux server installation containing `bf1942_lnxded.static`. The reference 1.61 ELF still requests the i386 loader (`/lib/ld-linux.so.2`), 32-bit glibc libraries and `libncurses.so.5` despite the filename. Provision those in the host or in a compatible x86 Linux userland. The native ARM64 tools can inspect content and run the relay. Supply the original mods, server settings and map list in the legacy instance. The checkout launcher works directly.

```sh
bin/openbf42-server base /srv/openbf42/wake
```

The launcher changes into the instance directory and replaces itself with the dedicated process. Arguments after the directory pass to the executable verbatim. Configure the classic game and mod per map using the original server’s `mods/bf1942/settings/maplist.con`. Each legacy client needs the content expected by that map. See the installed distribution’s Linux readme for engine-specific settings.

## Build the native tools

On Ubuntu 24.04 install the compiler, make, pkg-config, OpenSSL development files and JavaScriptCore. Python 3 runs the checks. macOS builds use Apple’s JavaScriptCore framework and CommonCrypto.

```sh
sudo apt-get install build-essential pkg-config libssl-dev libjavascriptcoregtk-4.1-dev python3
make -j4
make test
sudo make install
```

Successful [Linux builds](https://github.com/Toresu45/openbf42-server/actions/workflows/build.yml) also provide archives for x86-64 and ARM64 with binaries, example units and notices. Extract the artifact’s tarball and run the launcher from its `bin` directory. The packaged headless tool requires the Ubuntu 24.04 ABI, including the JavaScriptCoreGTK 4.1 and OpenSSL 3 runtime libraries.

The tools install under `/usr/local/bin` by default. For packaging use `DESTDIR` and `PREFIX`. To build just the radio service, run `make radio` with a C compiler. Game files and music come from the operator and players.

## Check original content and mod scripts

Pass the directory containing `Mods` (or `mods`), the selected mod directory name and a map name. On a dedicated installation the data root is usually the install directory itself. On a client install it may be named `Data`.

```sh
bin/openbf42-server round /srv/openbf42/wake bf1942 Wake
bin/openbf42-server round /srv/openbf42/neo DC_Neo Wake --extensions
bin/openbf42-server mod /srv/openbf42/neo/mods/DC_Neo weaponLock \
    --string projectile stingermissile --string station hand
```

Base round inspection skips the JavaScript manifest. The opt-in check reads only the selected mod’s manifest, uses one bounded JavaScriptCore context per module and preserves declaration order. Art and music can stay on the client. The hook command accepts repeated `--string KEY VALUE` and `--number KEY VALUE` arguments. Its output shows the commands a mod returns for that event. Feeding those commands into a networked world is a separate milestone.

The script fingerprint uses SHA-256 over the ASCII prefix `openbf42-api 1\n` (ending in a newline), followed by each module’s filename and exact evaluated file bytes in manifest order. Each field starts with a four-byte big-endian length. V1 modules can combine gameplay and UI, so the fingerprint includes every declared module. A future join also needs the selected mod identity, simulation schema and game content checks.

For an approved mod revision, obtain the expected digest from the reviewed release or operator configuration. `mod-digest` can fingerprint a trusted checkout during release preparation. On the host, pass that previously approved value to `round` or `mod`. Both commands hash the complete ordered script set, then evaluate the same in-memory bytes only after a match.

```sh
bin/openbf42-server mod-digest /srv/reviewed/DC_Neo
bin/openbf42-server round /srv/openbf42/neo DC_Neo Wake --extensions --require-digest "$APPROVED_SCRIPT_SHA256"
```

Local data checks loaded Wake and Stalingrad with five control points and 100 tickets per team using the loader’s default capacity of 16. Cassino (Road to Rome) initialized six control points and 50 Axis / 80 Allied tickets. Eagle’s Nest (Secret Weapons) initialized six control points and 100 tickets per team. DC Neo 0.8 returned a three-second lock rule from its existing gameplay script. Both the Desert Combat and Neo Wake inspections reported CON expression diagnostics on lines 1 and 36 of the selected control-point script. Matching initial totals alone cannot establish full mod parity.

## BF42Radio

Install the relay binary built by `make radio` on the game host. For a stock game port of 14567, use UDP 16509. For custom ports use the game port plus 1942, including the publicly mapped ports behind NAT. Start the relay explicitly when wanted.

```sh
build/bf42radiod 16509
```

Clients with the BF42Radio DLL discover this endpoint automatically. Unmodified clients can continue to play the same match. OpenBF42’s native client will need its own v9 adapter for shared music and voice. Existing local vehicle playlists provide a different feature.

Keep microphone capture, Opus encoding and decoding, playback and positional mixing on the players’ machines. The relay handles room and proximity filtering. Listeners with the song play their local copy using a track identifier and playback position. Cache misses can also generate Opus traffic and background file transfers. Colocation can shorten the path compared with a remote fallback relay. A separate process keeps this work outside the game tick. No comparative performance benchmark has been run. For a deployment decision, measure p95/p99 game tick time, radio delay and UDP egress with radio off, with cached music, and with voice and cold-cache downloads at the intended player count. [LuccaWulf’s BF42Radio](https://github.com/luccawulf/BF42Radio)

## Linux operation

The example systemd units assume the default install prefix. For the base unit, provision a non-root `openbf42` user and a writable instance directory such as `/srv/openbf42/wake`. For multiple instances assign distinct game, query and relay ports. Install the unit files and enable the services for that instance.

```sh
sudo install -m 0644 deploy/*.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now openbf42-base@wake
sudo systemctl enable --now openbf42-radio@16509
journalctl -u openbf42-base@wake -u openbf42-radio@16509 -f
```

The units restart failed processes independently. Use `-b ADDRESS` with the relay to bind one IPv4 interface. The compatibility test binds it on loopback. For the native server, prioritize per-instance config and state, read-only shared game content, graceful round shutdown and rotation, and tick-time and bandwidth metrics. Build for Linux x86-64 first and keep the source portable to ARM64. The original i386 engine still needs an x86-compatible host.

## Engineering milestones

Estimates are cumulative elapsed time for one full-time engineer already familiar with OpenBF42. They assume operator-supplied content, representative stock clients for acceptance and reuse of the client’s recovered systems.

| Milestone | Acceptance | Estimate from project start |
| --- | --- | --- |
| Operational base and radio pilot | Real stock and OpenBF42 clients finish a base round, rotate maps, and reconnect while the relay restarts. Repeat with a classic mod. | 1–2 weeks |
| First native modded multiplayer round | Two OpenBF42 clients join one map, agree on mod/API/script identity, observe one server-owned scripted effect, and recover state after a late join. | 6–12 weeks |
| Native base compatibility beta | Stock and OpenBF42 clients can deploy, drive, score, disconnect and rotate on selected base and classic-mod maps. Test loss, reconnects and a full server. | 3–6 months |
| Broad native replacement | Representative expansions and mods, additional game modes, AI/co-op, sustained-load results, operations and regression coverage. | 9–18+ months |

Use the symbol-bearing Linux i386 dedicated server as the behavior reference and the Windows dedicated server and retail clients as interoperability checks. Port the open source to modern CPUs. The first milestone reuses the legacy engine while native work proceeds. The largest uncertainty is accurate replication and timing across client versions and mods. Verify one full two-client round before narrowing the longer estimates.

## Source and licenses

The OpenBF42 runtime and portable game code use GPL-3.0-or-later. The radio code retains LuccaWulf’s MIT license. See [source revisions and third-party notices](THIRD_PARTY.md) and [LICENSE](LICENSE).
