# Con-NX2

Experimental independent PlayStation Plus Cloud Gaming client for Nintendo Switch 2 homebrew, based on the GPL-licensed [Con](https://github.com/houqai/Con-app) project. Unofficial; not affiliated with Sony or Nintendo.

**Goal:** run directly on Switch 2; no desktop or physical PlayStation required. A legitimate account with the appropriate subscription, entitlement, and service availability is required. This is a work in progress, not a working standalone cloud service client yet.

## 0.0.9 experimental · phone network test

Press **B** on the main menu. On a phone using the same trusted Wi-Fi, scan the QR with the camera and open the local HTTP link. A successful response confirms local connectivity. The link expires after two minutes or one successful request. **PLUS** cancels. The test only binds to a private IPv4 address. It uses no Sony credentials and cannot authenticate a PSN account. The **A** path still needs the Switch browser. QR rendering uses [Project Nayuki v1.8.0](https://github.com/nayuki/QR-Code-generator/tree/v1.8.0/c) under the MIT license reproduced in the source files.

The [NUPlay preview](https://github.com/amariscalc/NUPlay/tree/test/cloud-con-008) reads the [experimental channel](https://github.com/amariscalc/Con-NX2/blob/downloads/con-008/preview/channel.txt). Replace the earlier fixed NUPlay build once, open Cloud Gaming, select PS Plus Cloud Gaming and press **X**, **Y** to refresh and **A** to confirm. The manager checks the version, size, SHA-256 and Switch 2 marker. The standard NUPlay branch remains stable-only.

## Standalone mode · introduced in 0.0.8

**Experimental build status.** The [0.0.8 build](https://github.com/amariscalc/Con-NX2/actions/runs/53171778535) passed on retry with 64/64 ABI checks, Switch 2 OUN0 and NACP 0.0.8. The SDK server may intermittently return HTTP 403. Version 0.0.7 passed native linking. The 0.0.8 host tests passed 25 OAuth cases and seven simulated sessions. A separate Rust and FFmpeg test decoded 240 local frames. Live sign-in and cloud playback on Switch 2 remain unverified.

1. With an experimental build, copy `con-nx2.nro` to `/switch/con-nx2/` and open it from hbmenu. Standard NUPlay will offer downloads once a compatible stable release is available.
2. Press **A** and sign in through the system browser. The standalone path requires no PC or personal PS5.
3. Select an owned PS5 title with the D-pad and press **A**. Sony determines eligibility. The client requests 720p SDR and leaves any existing session running.
4. Press **PLUS** to cancel during the queue or **L + R + PLUS** to stop playback. If a request fails, check `/switch/con-nx2/client.log` and report the stage and result code only.

## Implementation and tests

- Real Con Rust engine cross-compiled for ARM64/libounce, Opus, FFmpeg H.264/HEVC playback, audio and input adapter. Earlier 0.0.5 native link and 64/64 ABI checks passed; the 0.0.6 native NRO linked successfully in Actions run 53168503115.
- Earlier hardware media benchmark: 59.43 fps H.264 and 59.29 fps HEVC with local 720p test patterns, not a real cloud game.
- Native system browser OAuth experiment (A): fresh CSRF state, exact callback validation, account and commerce grant. 25/25 host checks passed. Browser callback and cookie continuity are not yet verified on a console. The native A flow now retains the commerce token only in memory and requests the paginated owned PS5 entitlement library via TLS-validated libcurl, displays candidates and wipes the token. Mock tests cover active whole-game filtering, deduplication, malformed data, pagination and cancellation. The actual service response has not been tested.
- Allocation response parser now handles queue, migration and ready slots, validating address, handshake key and bounds before constructing the real engine configuration; 6/6 real-Rust/libsodium host cases pass. Press A on a candidate to request a cloud session. The standalone client now requests browser authorization, measures reachable data centers, handles queue and migration, and passes a validated allocation to the native player. PLUS cancels while waiting. L + R + PLUS stops playback.
- Seven simulated session cases passed with the real Rust configuration API. No live Sony session has been tested. The Switch 2 device profile and network fields may be rejected. This lists owned PS5 candidates only, not the full Plus catalog.
- Optional diagnostic paths: Y = desktop-authorized stream, X = account-free encrypted LAN transport test (no engine connection). 14/14 host ticket checks passed. These are not requirements for the planned standalone client.
- Privacy-safe diagnostic log: `/switch/con-nx2/client.log`. Never share a pairing key or callback URL.

## Build and test

See [port details](ports/con-nx2/README.md) for SDK requirements and pinned dependencies. The [native workflow](.github/workflows/native.yml) builds test artifacts, not public releases. 0.0.7 linked successfully in Actions run 53170637660.

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror ports/con-nx2/con_oauth.c tests/test_con_oauth.c -o /tmp/con-oauth-test
/tmp/con-oauth-test
sh tests/test_con_catalog.sh
sh ports/con-nx2/build-client-all.sh /path/to/new-build-directory
```

## NUPlay integration

The intended first stable release will expose `con-nx2.nro` and `SHA256SUMS` as release assets, including corresponding source and notices. NUPlay will install into `/switch/con-nx2/con-nx2.nro`, verify checksum and Switch 2 OUN0, and offer updates through its existing manager. Only the separate test branch offers previews.

## License and credits

GPL-3.0 as in upstream Con; see [LICENSE](LICENSE) and [third-party notices](THIRD-PARTY-NOTICES.md). Con's upstream engine and OAuth protocol formats are reused at pinned commit `7910b0686a4e4bf3e82febc035724fe82453a4b2`. The Horizon Rust platform support is pinned at `ff30ca80c01dcaed260f4284a8157c63352dae9f`. No Sony account credentials or protected game content are included.
