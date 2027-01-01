# Con-NX2 · Switch 2 client and diagnostics

**Experimental build status.** The [0.0.8 build](https://github.com/amariscalc/Con-NX2/actions/runs/53171778535) passed on retry with 64/64 ABI checks, Switch 2 OUN0 and NACP 0.0.8. The SDK server may intermittently return HTTP 403. Version 0.0.7 passed native linking. The 0.0.8 host tests passed 25 OAuth cases and seven simulated sessions. A separate Rust and FFmpeg test decoded 240 local frames. Live sign-in and cloud playback on Switch 2 remain unverified.

See the [standalone session guide](#008--standalone-session-and-player-integration) below. Earlier diagnostic sections describe individual components.

This separate component starts the actual [Con](https://github.com/houqai/Con-app)
cloud engine through its published C ABI 2 and is not included in NUPlay's
build or distribution. Upstream is GPL-3.0; the reference is pinned to
`7910b0686a4e4bf3e82febc035724fe82453a4b2`.
A compatible Con engine, built with its Opus support, is required.

- The application must supply a legitimately allocated `ConCloudConfig`.
  The standalone client handles browser grants, owned titles and allocation outside the engine. Diagnostic builds can run offline.
- The adapter owns the engine session, callback lifetime and two bounded
  media queues. It copies encoded video (including zeroed decoder padding)
  and decoded PCM before their borrowed pointers expire, preserves frame
  metadata and decode-only flags, rejects over-capacity video with
  `accepted=0`, and requests a keyframe on the client thread. It discards
  oldest queued audio under pressure. Video slots: 4 × 2 MiB; audio slots:
  16 × 32 KiB. These are experimental host defaults, not hardware measurements.
- The application consumes encoded H.264/H.265 via the video queue and PCM
  via the audio queue, and forwards `ConControllerState` to the engine.
  The experimental software decoder, framebuffer, PCM output and basic
  pad mapping are implemented below; integrated streaming, haptics, keyboard,
  GPU acceleration and timing are not yet validated.
- The owner calls start/pump/input/read/stop from a single application thread,
  never from callbacks. A reset requires stopping the upstream engine first.
  The runtime ABI guard rejects other ABI versions.

## Verification

`python3 tests/test_con_nx2.py` compiles the adapter on a host C compiler
using an explicitly mock engine. It exercises lifecycle, bounded queues,
borrowed memory, input and recovery; it does not verify the binary ABI or
run Rust, codecs, Sony authentication or streaming.

With a clean checkout of the pinned Con revision and cbindgen installed:

```sh
sh ports/con-nx2/check-upstream.sh /path/to/Con-app --host-test
```

On 2027-01-01 the pinned checkout and verified cbindgen 0.29.4 generated the real upstream header; the adapter compiled and its host test passed with that header. The first test links a stub engine, not the Rust engine.

The separate Linux host test builds and links the actual pinned Rust static engine (including Opus by default), using Rust/Cargo, cbindgen, CMake and a C compiler:

```sh
sh ports/con-nx2/check-engine-host.sh /path/to/Con-app
```

On 2027-01-01 the real engine built with Rust 1.101.0, linked with the adapter, rejected incomplete session input, started a worker aimed exclusively at a local UDP socket, and stopped/reset cleanly. The library was also compiled without Opus. The local sink sends no reply; no credentials, PSN handshake, allocated cloud session or actual streaming were tested in that host test.
## ARM64/Horizon build experiment

The external [horizon-switch](https://github.com/MakrSas/horizon-switch/tree/main/switch)
newlib target and standard library patches are pinned to
`ff30ca80c01dcaed260f4284a8157c63352dae9f`. They were originally written for
Switch 1: the target is not a guarantee of ABI compatibility with libounce.
The script uses a disposable Engine copy, aligns the direct and std libc
dependencies on patched 0.2.191, applies the upstream getrandom 0.2.17
patch, and selects Cortex-A78C, the CPU named by the Switch 2 SDK.

```sh
rustup toolchain install nightly-2026-10-25 --profile minimal --component rust-src
sh ports/con-nx2/check-engine-horizon.sh /path/to/Con-app /path/to/horizon-switch /path/to/new-build --check
# Use a different new build directory for an unoptimised static archive:
sh ports/con-nx2/check-engine-horizon.sh /path/to/Con-app /path/to/horizon-switch /path/to/new-dev-build --dev
```

On 2027-01-01 the real pinned Con engine and Rust std passed the target
`cargo check` without Opus and the unoptimised target build succeeded. The
archive `libcon_engine.a` was 31,776,048 bytes (SHA-256
`13982dd42cd13f0f53e03ebb8e110249b62427012ae979e67a10fd7f842a2883`) with
410 AArch64 ELF objects verified using readelf. The expected public
`con_engine_abi_version`, `con_session_start_cloud`,
`con_session_stop` and input functions are present. This is a static archive,
not a linked NRO; the exact size/hash may vary between build paths. The release build in this environment was killed
while compiling core (SIGKILL), so it is not a validated release configuration.
The initial attempt with the unpatched direct libc 0.2.190 failed; both libc
consumers now use the same patched 0.2.191.

## Native link and diagnostic NRO (2027-01-01)

The homebrew SDK ounce-devkit 20261117 (libounce `39406be1f25a`, SHA-256
`33cc5478324f8243dc801c3d4b8fe781885a306975f63937bd246ffdfd73cf79`) was
combined with devkitA64 GCC 15.2.0 and elf2nro/nacptool from the official
`devkitpro/devkita64` container (linux/amd64 manifest
`sha256:82575ea78651b530b2e232bb3799cfd1fe331514e053d5f724bb4b28191fb79d`,
verified toolchain layer
`sha256:da5be4661c9ac4e389f9e5f939e58bff7d32bc60569fa7c14e849d5246881691`).
The real C adapter and platform shim compiled with libounce headers.
The initial native link had exactly one unresolved symbol, `sysconf`;
the new shim implements the observed page-size query (4 KiB) and
process core count. The linked ELF has no undefined symbols.

The pinned bundled Opus codec (`opusic-sys 0.7.5`, `opus 0.4.0`) also
cross-compiled, and the full Rust archive contains 555 AArch64 ELF objects.
The diagnostic links actual Opus encode/decode functions, not a stub.
An ABI audit of the actual newlib headers vs Rust libc initially found
six differences: pthread attribute alignment, mutex size and alignment,
mutex attribute size and alignment, and IPv6 family offset. The local
`libc-ounce-abi.patch` corrects these without editing either upstream
checkout. After rebuilding std and Con with the same corrected libc, all
64 tested sizes, alignments, offsets and constants matched.

The final diagnostic NRO has NACP 0.0.1, OUN0 platform 2/version 1,
3,248,184 bytes and SHA-256
`a816d5e06aeb830d8019dc89f2e77c153d9b866ee3df1c7bc9c2444e463bc3e3`.
It is intentionally not registered in NUPlay until hardware validation.
The build is unoptimised Rust, not a release benchmark. The codec
was built as native AArch64 C with NEON code present; the first build
used CMake's baseline architecture flags and no Opus TLS relocations
were observed. The reproducible script explicitly requests Cortex-A78C
and soft thread-pointer flags for new builds.

### Reproduce

With DEVKITPRO pointing to the SDK and devkitA64, Rust nightly as above,
cbindgen 0.29.4, CMake and Python 3 installed:

```sh
sh ports/con-nx2/check-engine-horizon.sh /path/to/Con-app /path/to/horizon-switch /path/to/new-build --dev-opus
python3 ports/con-nx2/audit-libc-abi.py /path/to/new-build /path/to/horizon-switch
sh ports/con-nx2/build-probe.sh /path/to/Con-app /path/to/new-build/engine/target/aarch64-nintendo-switch-newlib/debug/libcon_engine.a /path/to/new-probe /path/to/opusic-sys-0.7.5/opus/include
```

The diagnostic shows progress and records `/switch/con-nx2-diagnostic/probe.log`.
It checks the monotonic clock, a local Opus encode/decode round trip of
silence, rejection of an incomplete session configuration and the Rust
worker lifecycle against a **loopback-only UDP sink**; it never logs in
or contacts a remote service. Press PLUS to exit. The user supplied `probe(9).log` from Switch 2: monotonic clock PASS,
Opus round trip PASS, incomplete session rejected, local UDP worker
lifecycle PASS. This is hardware validation of the local test only.

## Media pipeline / independent diagnostic 0.0.2

- `con_media.c`: FFmpeg H.264 and HEVC software decoding, Annex-B complete
  access units, cached parameter sets, keyframe gating, decode-only timestamps,
  bounded 1080p SDR frames and RGBA conversion. HDR is explicitly unsupported.
- `con_output_nx2.c`: libounce linear 1280x720 framebuffer, aspect-fit CPU
  scaling, four bounded audout buffers, stereo PCM conversion and basic HID
  mapping. Digital triggers only, no touch/haptics/gyro; no A/V clock yet.
- `con_player_nx2.c`: owner-thread integration of the Con queues, decoder,
  presentation, controller forwarding, and keyframe recovery. Audio may
  drop on backpressure; performance and sync are unmeasured. Compiled for
  Cortex-A78C, but not linked to Rust or exercised as a full player yet.

Host test with FFmpeg 7.1.6 and the real pinned header: generated H.264/HEVC
patterns, parameter sets, non-keyframe gating, decode-only, RGBA and PCM PASS.
The media diagnostic links with actual devkitPro Switch portlibs FFmpeg 7.1
(libavcodec 61, libavutil 59, libswscale 8), libdav1d and zlib, and
libounce. These libraries are reused rather than reimplemented.
The independent ELF links with no undefined symbols; NRO 0.0.2 has OUN0
platform 2/version 1, 12,595,256 bytes in this build. User-provided `media(1).log` confirms all 0.0.2 hardware checks: framebuffer and decoder initialisation, H.264 and HEVC decode/presentation submission, audio initialisation and silent PCM playback counter, A-to-Circle mapping twice, and clean exit. This is not a sustained performance or streaming test.

Build with the SDK, Switch portlibs, generated upstream ABI header, host
FFmpeg (libx264/libx265 encoders), Python and tools:

```sh
python3 tests/test_con_media.py
sh ports/con-nx2/build-media-probe.sh /path/to/generated-header /path/to/new-media-build
```

Copy the resulting NRO into `/switch/con-nx2-media/`. The diagnostic
shows an H.264 pattern, then an HEVC pattern; A toggles the two and checks
Circle mapping. PLUS exits. It submits silent PCM and checks the audout
played-sample counter. Collect `/switch/con-nx2-media/media.log`.
It contains no Rust engine, credentials, login or remote streaming.
Use the prior probe separately for Rust/Opus/UDP.

Next: combined real-engine link and player loopback test, sustained hardware benchmark, A/V latency and accelerated presentation investigation, then user-authorised cloud account/session integration. No PS Plus streaming
is available yet. No diagnostic is registered in the NUPlay downloader.

## Sustained media benchmark 0.0.3

The independent benchmark generates two synthetic 1280×720 SDR 60 fps
streams, 120 frames each, low-delay H.264 and HEVC, no B frames, a keyframe
every 60 frames. FFprobe provides the exact complete access-unit boundaries.
Each is decoded twice: with RGBA conversion and sample checksum alone, then
with framebuffer submission. The 720p framebuffer fast path skips redundant
black filling and scaling when the source dimensions already match.

The native NRO logs completed frames, total throughput, per-packet average,
p95, maximum and count over 16.67 ms, total presentation time, and matching
checksums. Per-packet timing includes conversion and, in the second pass,
framebuffer submission. It is not end-to-end network or display latency.
Audio, Rust engine and network are not part of this benchmark.

Host FFmpeg 7.1.6 test on 2027-01-01: 120/120 frames for each codec on both
passes, matching sampled RGBA checksums and rejection of an invalid packet.
No host throughput number is a Switch 2 performance claim. The libounce
build has no unresolved symbols, OUN0 platform 2/version 1, NACP 0.0.3.
The user supplied `bench.log` from Switch 2: all four passes completed 120/120 frames, zero errors, matched checksums, and clean exit.

| Hardware 720p SDR | H.264 | HEVC |
| --- | ---: | ---: |
| Decode + RGBA throughput (fps) | 286.24 | 99.35 |
| With framebuffer (fps) | 59.43 | 59.29 |
| Decode submit mean (ms) | 3.493 | 10.065 |
| With framebuffer p95 (ms) | 17.587 | 17.630 |
| With framebuffer maximum (ms) | 31.877 | 25.434 |
| With framebuffer packets over 16.67 ms | 35/120 | 66/120 |

This validates offline sustained software decoding at 720p, not online A/V sync or network latency. Presentation waits for the display; the over-budget counts are not lost frames.

```sh
python3 tests/test_con_media_bench.py
sh ports/con-nx2/build-media-bench.sh /path/to/generated-header /path/to/new-bench-build
```

Copy `con-nx2-bench.nro` into `/switch/con-nx2-bench/`, launch from hbmenu,
wait for the moving patterns to finish and press PLUS. Collect
`/switch/con-nx2-bench/bench.log`. No NUPlay manager registration or PSN login.

## Combined player development (0.0.4 source)

The platform-independent `con_player_core` now drives the actual adapter
queues and FFmpeg, with a borrowed native or host audio/video sink. A
local queue epoch is carried on video metadata so the player can process
already queued pictures before resynchronising at the next affected
access unit. Upstream decode-only pictures are not intentionally flushed
just because they report repaired loss; local queue loss still gates on
a keyframe. Audio holds one bounded PCM frame when the output is full and
drops it on newer queue loss, rather than blocking video/input. Transient
input and recovery errors increment counters; terminal session state is
reported separately.

Host tests: the real generated ABI header, production queues and FFmpeg
decoded synthetic engine-event fixtures, checked local-loss keyframe
recovery, retry of blocked audio, controller and terminal state. A
separate test linked the actual previously built Rust host archive and
FFmpeg into one process, started the real localhost UDP worker, created
the player core and decoded 240 independent local fixture frames without
errors. It received no cloud media and did not connect to Sony.

```sh
python3 tests/test_con_player_core.py
CON_HOST_ARCHIVE=/path/to/host/libcon_engine.a CON_ENGINE_INCLUDE=/path/to/generated-header python3 tests/test_con_player_real.py
```

All nine C translation units for the native combined diagnostic compiled
against the actual libounce/FFmpeg headers for AArch64. A reproducible
link script is provided:

```sh
sh ports/con-nx2/build-combined-probe.sh /path/to/generated-header /path/to/ARM64/libcon_engine.a /path/to/new-combined-build
```

The previous native Rust archive was not retained in the current build
environment; the host archive cannot be substituted. Therefore 0.0.4
has not been linked as a native ELF/NRO yet. The future local diagnostic
would check player setup, loopback worker, independent media fixtures,
audio counter and clean teardown in one process. It cannot authenticate,
request entitlements or play a remote stream. Do not register in NUPlay
or advertise the port as a working PlayStation cloud client yet.

## Experimental client 0.0.5 — desktop-authorized direct stream

The native launcher now supports an opt-in one-use encrypted LAN handoff
from the actual pinned upstream Con desktop app. The small desktop patch
reuses its own sign-in page, catalogue, entitlement verification and cloud
allocator. It hands only an allocated `CloudStreamSlot` to an independent
Python/libsodium sender. No PSN password/token is transferred or stored
on Switch. The native client validates the ticket, creates the actual
Con engine and drives the previously tested FFmpeg/audio/input player.
It logs only numeric states and counters; L+R+PLUS exits.

**This is an experimental partial port, not a fully standalone client or
a validated PlayStation Plus stream.** Swift/Foundation authorization
still runs on the desktop. Service acceptance of a transferred allocation
is unknown. It has not been tested with a Sony account.

- `tests/test_con_ticket.py` linked the actual Linux Rust archive and
  libsodium: seven encrypted ticket tests passed, including tamper, wrong
  key, truncation, oversize and private server address rejection.
- All eight native client C translation units compiled with the actual
  libounce/newlib SDK. GitHub Actions run 53160401328 cross-compiled the
  actual ARM64 Rust engine and linked both native OUN0 NROs; 64/64 static
  ABI comparisons passed. Console execution remains outstanding.
- `build-client-all.sh` rebuilds the pinned Rust dependencies, audits the
  ABI and links both the client and combined diagnostic; an SDK with
  Switch FFmpeg and libsodium, cargo/rustup, cbindgen, host ffmpeg and
  network access is required.
- The desktop Swift patch has been checked against the pinned upstream
  source. The Linux desktop CI workflow and interactive launcher now
  automate the patched build; the desktop build and runtime remain unverified.
  The interim flow
  requires a desktop and same trusted LAN, no account credential sharing.

See [bridge setup](bridge/README.md). No release, installer or availability
claim for PS Plus in NUPlay until native playback is demonstrated.

## Experimental client 0.0.6 — account-free LAN validation

- GitHub Actions run 53161456746 built the patched Linux desktop Con and
  its login helper. No service session has been tested.
- Start the native client, press X for the encrypted offline LAN test,
  and on a PC with Python 3 and libsodium run
  `python3 send_ticket.py --offline-test`. Enter the displayed IP, port,
  and one-use key locally. Y selects the optional desktop-authorized mode.
- Offline and live tickets use different authenticated magic values.
  The offline receiver checks a fixed synthetic payload with a reserved
  documentation-only IP and never returns a playable config or starts
  the engine. A production receiver rejects test tickets and reserved IPs.
- Client logs include pairing counters, connection state, timeout, periodic
  frame/audio/drop/error counters and exit cause UI, without secrets.
- Host: 14/14 ticket tests passed against real libsodium/Rust; modified
  native C files cross-compiled. On-console validation still pending.

## Standalone Switch 2 authorization (0.0.6)

A opens the system browser to the Sony account page and then attempts
its commerce entitlement grant through the same browser. The callback
parser validates the exact redirect and a fresh random state, rejects
duplicate or malformed fields, and clears all returned secret values.
The URL builders also support PS5 cloud and stream grants using dynamic
client IDs. No PC is involved in this new path. It is an authentication
probe, not a fully playable standalone client: browser support for custom
URI callbacks and session-cookie continuity must be verified on hardware.
The public login client IDs and request formats are adapted from the pinned
Con source; there is no password scraping, cookie extraction or token
persistence. No log contains raw URLs, codes, tokens or account data.
The new 25 host OAuth checks and ARM64 C compile passed. Native commerce
HTTP client, catalog, allocation lifecycle and playback integration remain
to be implemented. Independent releases will be supplied by
https://github.com/amariscalc/Con-NX2.

## 0.0.7 — standalone owned-library stage

- 0.0.6 native CI run 53168503115 passed. A now performs the existing
  account and commerce browser grants and queries the owned library from
  the Switch using libcurl with TLS peer/host verification and no redirects.
  Bearer token is held in RAM only; no cookie capture, no credential logging,
  no PC. Browser callback and cookie continuity still need hardware testing.
- The first library is deliberately PS5 license candidates, not the full
  subscription catalog or guaranteed playable cloud games. The real server
  still decides entitlement and allocation. It filters active whole games,
  prioritizes native PS5 license, deduplicates, limits response/page counts,
  and shows the result using d-pad navigation. HTTP refusal is surfaced,
  never bypassed. PLUS cancels before/during requests.
- Allocation response parser (not wired to live session lifecycle) converts
  ready IPv4 slots into the real engine configuration, rejects reserved
  addresses and invalid handshake material, and handles queue/migration.
  Host tests passed: 6/6 real Rust/libsodium allocation tests; owned-library
  fixtures and HTTP preflight; 25 OAuth tests. No Sony account or live
  service access used.
- cJSON 1.7.19 is vendored in third_party/cjson under its MIT license;
  original upstream blob hashes recorded there. Native link now includes
  the SDK libcurl (system TLS trust). 0.0.7 final link passed in Actions run 53170637660.

## 0.0.8 — standalone session and player integration

This supersedes earlier limitations about the desktop and missing HTTP path.
Choose A, sign in through the browser, select an owned PS5 candidate and press A.
Cloud and streaming grants share the ephemeral device ID. Commerce credentials
are cleared before session creation. The client requests a non-forced lock,
checks public IPv4 centers, prefers the lowest measured RTT and requests 720p SDR.
PLUS cancels during requests or queue polling. The queue budget is 15 minutes.
L + R + PLUS stops playback. A launch requires service approval.

The Switch 2 platform profile, network fields, browser callbacks, account
eligibility and live playback remain unverified. Session tests use simulated
HTTP, browser, probe and time callbacks with the actual engine configuration API.
Run from the root with a matching host engine archive and header directory.

```sh
P=ports/con-nx2
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$CON_ENGINE_INCLUDE" -DCJSON_NESTING_LIMIT=32 \
  "$P/con_session.c" "$P/con_allocation.c" "$P/con_ticket.c" "$P/third_party/cjson/cJSON.c" \
  tests/test_con_session.c "$CON_HOST_ARCHIVE" -lsodium -lpthread -ldl -lm -lrt -lutil -o /tmp/con-session
/tmp/con-session
```
