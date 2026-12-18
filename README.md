# CrossPoint Reader — Performance Fork (`daily`)

> **Personal experimental performance fork** of [crosspoint-reader/crosspoint-reader](https://github.com/crosspoint-reader/crosspoint-reader), paired with my custom performance fork of [Free-Ink/freeink-sdk](https://github.com/brooksilg/freeink-sdk) (`brooksilg/freeink-sdk`), focused on cutting page-turn latency and making anti-aliased (AA) reading feel fast and responsive.
>
> All optimizations across both repositories are maintained as clean, standalone stacked PRs aimed for upstream once validated across hardware.
---

## Visual Comparison (Measured Xteink X3 `UC8253`, Real-Time 1.0× Speed)

### 5-Tap Rapid Page Flip (AA Enabled)
Stock CrossPoint stays locked for `~1.47 s` per turn while completing every full B/W + AA pass — skipping intermediate pages blindly until the queue drains. This fork cancels in-flight AA on a quick 2nd tap (**Option A**), flips rapidly in crisp B/W (`~607 ms/page`) so you can visually skim (**Option B**), and settles smooth 4-level AA in a single clean pulse `350 ms` after you stop.

![5-Tap Rapid Page Flip Comparison](docs/media/burst-flip-comparison.gif)

### Single Page Turn Phase Race (AA Enabled)
By overlapping grayscale LSB rasterization into the panel's `BUSY` waveform, eliminating redundant SPI plane writes, removing wasted mid-page `POF`/`PON` rail cycling, and adding an experimental **Smart (1.5 s)** sunlight fading mode, full 4-level AA turns drop below **1 second** on the Xteink X3.

![Single Page Turn Phase Race](docs/media/single-turn-comparison.gif)

---

## Measured Hardware Benchmarks

![Xteink X3 Measured Latency Benchmarks](docs/media/x3-benchmarks.svg)

### Xteink X3 (`UC8253`, Hyperion EPUB, Georgia Heavy Plus 2 AA 15pt)

| Scenario | Stock `v2.1.0` (`665c2ec`) | This Fork (`fadingFix = On`) | This Fork (`fadingFix = Smart 1.5s`) | Improvement |
|---|---:|---:|---:|---:|
| **Single normal turn (4-level AA)** | `1,464 – 1,471 ms` | `1,153 – 1,165 ms` | **`979 – 987 ms`** (warm) / `1,108 ms` (cold) | **−305 ms (−21%)** to **−485 ms (−33%)** |
| **1st turn interrupted by 2nd tap** | `1,477 ms` (waits for full AA) | **`714 – 717 ms`** | **`712 ms`** | **−760 ms (−52%)** |
| **Burst page turn while skimming** | `1,471 ms / page` | **`606 – 629 ms / page`** (`preBwMid`) | **`607 – 617 ms / page`** (`preBwMid`) | **~2.4× faster + live visual skim** |
| **Post-burst AA settle** | N/A | **`552 ms`** (single gray pulse) | **`526 ms`** (single gray pulse) | Single subtle pulse (no double flash) |
| **Mid-burst periodic full-refresh page** | `~2,800 ms` stall | **`609 ms`** (deferred until stop) | **`609 ms`** (deferred until stop) | Zero mid-burst freeze |
| **SD progress writes during 5-tap flip** | 2–5 writes mid-burst | **0 mid-burst** (1 flush on settle) | **0 mid-burst** (1 flush on settle) | Zero SD bus stall during flips |

*(Xteink X4 and Onyx BOOX Picco live hardware benchmark tables will be added here as soon as they are profiled.)*

---

## Device Support & Testing Matrix

This fork **only publishes pre-release firmware builds for hardware I physically own and test**. Other boards remain in the upstream codebase, but I cannot offer official builds or support for hardware I don't have on hand.

### Actively Testing (Hardware on Hand)
| Device | Controller / Build Env | Current Status |
|---|---|---|
| **Xteink X3** | `UC8253` (`gh_release` / `default`) | **Benchmarked & daily-driven** (logs above) |
| **Xteink X4** | `SSD1677` (`gh_release` / `default`) | **Testing next** (shares unified ESP32-C3 binary with X3) |
| **Onyx BOOX Picco** | `picco-gh_release` | **Testing next** |

### Arriving Soon
| Device | Build Env | Status |
|---|---|---|
| **Xteink X4 Pro** | `x4pro-gh_release` | **In the mail** — will be added to the automated release matrix once verified |

### Wishlist / Untested (No Official Builds Yet)
Hardware supported upstream that I'd love to validate over time (PR feedback and serial logs from owners welcome!):
- **Xteink X4 Classic** (`x4c`) and newer controller batches (**X3 `UC8279d`**, **X4 `UC8179` / `UC8279`**)
- **Waveshare 3.97"** (`ws397`), **Sticky** (`sticky`), **PaperMono** (`papermono`), **Metalio EInk4** (`metalio_eink4`), **Eego A4** (`eego_a4`), **OnePage** (`onepage`)

---

## What's Inside — Two-Layer Optimization Architecture

These builds combine **reader/application-layer optimizations** in this repository with **low-level e-ink controller driver optimizations** in my custom fork of **`freeink-sdk`** ([`brooksilg/freeink-sdk`](https://github.com/brooksilg/freeink-sdk)).

### 1. Custom `freeink-sdk` Fork Optimizations ([`brooksilg/freeink-sdk`](https://github.com/brooksilg/freeink-sdk))
Built directly into the display driver submodule (branched from CrossPoint's pinned SDK base `f588436`):
- **Async Fast & Grayscale Base Refreshes on X3 (`Uc8253X3Driver` — [SDK PR #1](https://github.com/brooksilg/freeink-sdk/pull/1)):** Implements `displayStart()`, `displayGrayscaleBaseStart()`, and `displayFinish()`, exposing `asyncBase = true`. Instead of sitting idle for the `~484 ms` `preBwMid` BUSY waveform, the ESP32-C3 rasterizes the grayscale LSB plane in parallel (`~65 ms` overlapped).
- **Pre-Strip `DTM1` SPI Skip on X3 ([SDK PR #1](https://github.com/brooksilg/freeink-sdk/pull/1)):** Eliminates the redundant 52 KB `DTM1` SPI transfer (`~27 ms/page`) after `displayGrayscaleBaseStart()` because grayscale strip uploads immediately overwrite `DTM1`. Tracks `_dtm1StaleAfterBase` so an aborted AA pass resyncs **only** `DTM1` cleanly, while leaving blocking `displayGrayscaleBase()` untouched for non-reader callers (`SleepActivity`, `BmpViewerActivity`).
- **Universal `powerOffBetweenFrames()` Across X3 & X4 Controllers ([SDK PR #2 — Experimental](https://github.com/brooksilg/freeink-sdk/pull/2)):** Ungates idle panel rail power-down from Picco-only and implements it across `UC8253`, `SSD1677`, `UC8179`, `UC8279`, and `UC8279X4`. Tracks `_poweredOffBetweenFrames` so waking from an idle `POF` does **not** falsely trigger a cold-start `Half`/`Full` refresh flash while controller RAM stays intact.

### 2. CrossPoint Reader Optimizations (Stacked PRs)

| PR | Repo | Summary | Maturity |
|---|---|---|---|
| **[CP PR #1](https://github.com/brooksilg/crosspoint-optimized/pull/1)** (`perf/interruptible-aa`) | This repo | Interruptible AA cancellation before `displayGrayBuffer()` (never aborts mid-`BUSY`), deferred SD `saveProgress()`, `60 ms` turn gap (`200 ms → 60 ms`). **Zero SDK changes.** | Ready for upstream |
| **[CP PR #2](https://github.com/brooksilg/crosspoint-optimized/pull/2)** (`perf/adaptive-burst-aa`) | This repo | Adaptive burst-dwell deferred AA (`1.5 s` burst window, `350 ms` settle dwell), dynamic X3 `preBwMid` burst LUT (single-pulse settle), deferred periodic full clean during bursts, keep rails powered between AA passes. | Testing X4 + Picco |
| **[SDK PR #1](https://github.com/brooksilg/freeink-sdk/pull/1)** (`perf/uc8253-async-base`) | `brooksilg/freeink-sdk` | `Uc8253X3Driver` async refresh + `displayGrayscaleBaseStart()` + pre-strip `DTM1` skip. | Testing X3 soak |
| **[CP PR #3](https://github.com/brooksilg/crosspoint-optimized/pull/3)** (`perf/x3-async-grayscale-base`) | This repo | Wire `displayGrayscaleBaseAsync()` overlap on X3 and lower `PLANE_BUF_HEADROOM` (`60 KB → 48 KB`). | Testing X3 soak |
| **[SDK PR #2](https://github.com/brooksilg/freeink-sdk/pull/2)** (`feat/universal-power-off-between-frames`) | `brooksilg/freeink-sdk` | Universal `powerOffBetweenFrames()` across X3 & X4 controllers without false cold-start `Half`/`Full` promotion. | **Experimental (Draft)** |
| **[CP PR #4](https://github.com/brooksilg/crosspoint-optimized/pull/4)** (`feat/smart-fading-fix`) | This repo | **Settings → Display → Sunlight Fading Fix: `Off / On / Smart`** (`1.5 s` idle rail `POF` under `RenderLock`, immediate `POF` at sleep entry). | **Experimental (Draft)** |

## Releases & Flashing Safely

- **Device-Scoped Releases:** The [`.github/workflows/daily-release.yml`](.github/workflows/daily-release.yml) workflow builds **only** tested device binaries (`xteink-x3-x4`, `boox-picco`, and `xteink-x4pro` once tested) and publishes them as GitHub Pre-Releases with SHA-256 checksums.
- **Safe App-Only Flashing (Keep Stock Firmware Intact):**
  - Some retail devices ship with a partition table different from `partitions.csv` (e.g. `app0=0x10000`, `app1=0x780000`, `spiffs=0xef0000`). **Do not overwrite `0x8000` (partition table)** or you may relocate SPIFFS.
  - Back up `0x8000` (`4 KB`) and `0xe000` (`8 KB` `otadata`) first, then flash `firmware.bin` **app-only** to your active OTA slot (or empty `app1` slot) with `esptool`.

---

## Credits & Upstream
Built on top of the awesome open-source [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) firmware and [Free-Ink SDK](https://github.com/Free-Ink/freeink-sdk). All upstream licensing applies.
