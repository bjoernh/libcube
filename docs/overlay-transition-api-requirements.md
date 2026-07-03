# libcube overlay + transition API — normative wire contract (W3)

Status: NORMATIVE. This document transcribes the **frozen** wire contract that the
libcube (C++) client must speak for the Cube 2.0 compositor's client-overlay and
transition surface. The wire authority is the daemon (`cubed`) and the
`cube-proto` crate at rev **b2d9dc4**
(`components/core/crates/cube-proto/src/{request,event,error,value}.rs`, frozen by
`tests/wire_roundtrip.rs`). libcube hand-rolls its JSON in `src/control/Codec.cpp`;
it does **not** share the Rust types, so every shape below must be reproduced
byte-exactly. If a shape here disagrees with cube-proto at rev b2d9dc4, cube-proto
wins — do not diverge.

This API must stay **feature-symmetric with cubekit** (the Rust SDK): the same
capabilities — acquire an over-self overlay, present ARGB8888 into the returned
layer, release, observe dismissal, read input while modal, request a transition on
focus/launch — land in both SDKs. cubekit gets the shapes for free by bumping its
`cube-proto` git pin; libcube must hand-add them.

SDS references: v7 §5.13 (compositor / layers / overlays / transitions), §5.7.1
(modal input grab), §6.1 (control-plane command/event catalogue and worked
examples).

---

## 1. Requests

All requests are single JSON objects, framed as today (one datagram on
`/run/cube/ctl` SEQPACKET; length-framed on `/run/cube/admin` STREAM). The
internal tag key is `"cmd"`; each request carries a client-chosen `"id"` (u64)
correlated to its response. cube-proto sets `deny_unknown_fields` on the request
enum — **never emit a key not listed here**, or the daemon rejects the request.

### 1.1 `overlay.acquire` — acquire a client overlay layer

Source: `request.rs` `Request::OverlayAcquire { id, z?, input? }`.

Fields:
- `cmd`: `"overlay.acquire"` (required).
- `id`: u64 (required).
- `z`: i32 (OPTIONAL). Stacking order among overlays; daemon default is `1` when
  omitted. **Omit the key entirely when unset** (serde `skip_serializing_if`).
- `input`: string (OPTIONAL), one of `"none"` | `"modal"`. Daemon default is
  `"none"` when omitted. `"none"` = purely visual, input keeps flowing to the
  focused base app. `"modal"` = push an input grab so non-reserved controller
  events route to this overlay's owner while it is shown (§5.7.1). **Omit when
  unset.** (Enum `OverlayInputMode`, `rename_all = "snake_case"`.)

Worked examples (§6.1, `wire_roundtrip.rs::overlay_acquire_release_dismissed_roundtrip_sds_5_13`):

```json
{"id":40,"cmd":"overlay.acquire","z":1,"input":"modal"}
{"id":41,"cmd":"overlay.acquire"}                          // minimal: both omitted
{"id":41,"cmd":"overlay.acquire","input":"none"}           // visual-only
```

OK response carries the assigned layer id in `result`:

```json
{"id":40,"ok":true,"result":{"layer":7}}
```

`result.layer` is a u32. It is used on subsequent `present {layer}` and on
`overlay.release {layer}`.

Capability failure (client without overlay capability) returns `EPERM` — see §3.

### 1.2 `overlay.release` — release an acquired overlay layer

Source: `request.rs` `Request::OverlayRelease { id, layer }`.

Fields:
- `cmd`: `"overlay.release"` (required).
- `id`: u64 (required).
- `layer`: u32 (required) — the id returned by `overlay.acquire`.

```json
{"id":42,"cmd":"overlay.release","layer":7}
```

OK response is the empty `{"id":42,"ok":true}` form. Releasing also triggers an
`overlay.dismissed {reason:"released"}` event to the owner (§2.1).

### 1.3 `present` — optional `layer` field

Source: `request.rs` `Request::Present { id, seq, buffer_id, damage?, layer? }`.

W3 adds an OPTIONAL `layer` (u32) to the existing present request:
- Absent **or** `0` ⇒ the connection's **base** layer (the v6 behaviour — current
  `encodePresent` shape, unchanged).
- A `layer` id returned by `overlay.acquire` ⇒ that overlay layer.

**Omit the key when targeting base** to keep the legacy shape byte-identical;
`layer:0` is also accepted but the canonical libcube base present omits it.

Worked examples (`wire_roundtrip.rs::present_with_layer_field_roundtrips_sds_5_1`):

```json
{"id":41,"cmd":"present","seq":1,"buffer_id":2,"layer":7}
{"id":11,"cmd":"present","seq":100,"buffer_id":0,"damage":{"x":0,"y":0,"w":384,"h":64},"layer":0}
```

Implementation note: `Codec.cpp::encodePresent` currently takes `(id, seq,
bufferId)`. Add an overload / optional `std::optional<uint32_t> layer` and emit
`"layer"` only when present and non-zero.

### 1.4 `launch` / `focus` — optional `transition` field

Source: `request.rs` `Request::Launch { id, app, transition? }` and
`Request::Focus { id, app, transition? }`, with
`TransitionSpec { kind, duration_ms? }` and
`TransitionKind ∈ "cut" | "crossfade"` (`rename_all = "snake_case"`).

`transition` is OPTIONAL on both verbs. Absent ⇒ `cubed` applies its configured
default. The nested object:
- `kind`: `"cut"` | `"crossfade"` (required when `transition` present).
- `duration_ms`: u32 (OPTIONAL). Absent ⇒ daemon default; `0` ≡ `cut`. `cubed`
  clamps to a sane range. **Omit when unset.**

`TransitionSpec` carries `deny_unknown_fields` — only `kind` and `duration_ms`.

Worked examples (`wire_roundtrip.rs::transition_field_roundtrips_on_*`):

```json
{"id":30,"cmd":"focus","app":"snake","transition":{"kind":"crossfade","duration_ms":250}}
{"id":31,"cmd":"launch","app":"pixelflow","transition":{"kind":"cut"}}
```

`cut` (or `duration_ms:0`) is the hard-cut opt-out reproducing v6's abrupt swap.
`wipe` / `dissolve` / `push` are reserved and NOT valid wire tokens in v7 — do not
emit them.

### 1.5 `buffer.register` — ARGB8888 for overlay buffers

Source: `request.rs` `Request::BufferRegister { id, buffer_id, format, width,
height, stride, size }`; `value.rs` `Format ∈ "RGB565" | "ARGB8888"`.

Base/app layers are `RGB565` (no alpha) — the existing `encodeBufferRegister`
hard-codes `"format":"RGB565"`. **Overlay** layer buffers MUST be registered with
`"format":"ARGB8888"` (4 bytes/pixel, real alpha byte for `over` compositing —
§5.13 / §6.1, `wire_roundtrip.rs::argb8888_format_roundtrips`). The wire token is
exactly `"ARGB8888"`.

`stride`/`size` follow the format: ARGB8888 is `width*4` bytes/row. The buffer fd
is passed via `SCM_RIGHTS` exactly as the base path (sealed POSIX shm).

Implementation note: `Codec.cpp::encodeBufferRegister` must take the format as a
parameter (or gain an ARGB8888 overload) instead of hard-coding `RGB565`.

---

## 2. Events

Events are internally tagged on `"event"` and arrive unsolicited on the same
connection; libcube decodes them in `Codec.cpp` into a `WireEvent` variant
(`Messages.h`).

### 2.1 `overlay.dismissed` — overlay no longer composed

Source: `event.rs` `Event::OverlayDismissed { layer, reason }`;
`OverlayDismissReason ∈ "released" | "focus_lost" | "blanked"`
(`rename_all = "snake_case"`).

Fields:
- `event`: `"overlay.dismissed"`.
- `layer`: u32 — the dismissed overlay layer id (matches a prior acquire).
- `reason`: one of
  - `"released"` — the owner released it (`overlay.release`) or its connection
    closed.
  - `"focus_lost"` — its base app lost focus, taking its over-self overlay with
    it.
  - `"blanked"` — the display blanked.

```json
{"event":"overlay.dismissed","layer":7,"reason":"released"}
{"event":"overlay.dismissed","layer":7,"reason":"focus_lost"}
{"event":"overlay.dismissed","layer":7,"reason":"blanked"}
```

On receipt the owner MUST stop presenting into `layer`. libcube needs a new
`EvOverlayDismissed { std::uint32_t layer; std::string reason; }` struct added to
the `WireEvent` variant in `Messages.h`, decoded in `Codec.cpp`, and surfaced to
the app (callback / queue) so it can tear down its overlay state.

### 2.2 Input while modal — `input.event` (unchanged shape)

There is **no new input event** for modal overlays. While a `"modal"` overlay is
shown, `cubed` routes non-reserved controller input to the overlay owner over the
**existing** `input.event` / `input.snapshot` / `input.dropped` path
(`event.rs::InputEvent`, already modelled as `EvInputEvent` etc.). The grab/ungrab
boundary reuses the synthetic-release + fresh `input.snapshot` machinery from focus
transitions (§5.7.1). Reserved keys (Back/Home/Power) are never delivered to the
overlay. The libcube modal consumer therefore reads input exactly as a focused app
does — the only client-side requirement is that the overlay owner consume
`EvInputEvent` while its modal overlay is live.

---

## 3. Error

Source: `error.rs` `CubeErrno::EPERM`.

W3 adds `EPERM` to the closed errno set (§5.3 / §5.13 / §6.1): an
`overlay.acquire` from a client **without overlay capability** is rejected with
`EPERM`. It serializes to/from its uppercase name and rides the standard error
envelope:

```json
{"id":40,"ok":false,"error":{"code":"EPERM","message":"overlay capability denied","context":{}}}
```

libcube's `WireResponse` already carries `error_code` / `error_message` as strings,
so decoding needs no struct change — but the public overlay API must surface
`EPERM` distinctly (e.g. a typed "overlay not permitted" error) so callers can
distinguish capability denial from transport/other failures.

---

## 4. Expected libcube public API

The public surface must let a client (an app or the launcher on
`/run/cube/ctl`) do the full overlay lifecycle over **its own** base layer, plus
request transitions on focus changes. Suggested shape (final naming at the
implementer's discretion, but feature-symmetric with cubekit's backend API):

1. **Acquire an overlay over self.**
   - `acquireOverlay(z?, inputMode = None|Modal) -> Layer` (or an error;
     `EPERM` surfaced distinctly). Returns the assigned `layer` id (u32).
   - Maps to `overlay.acquire` (§1.1); parses `result.layer`.

2. **Present an ARGB8888 buffer to the returned layer.**
   - Register an ARGB8888 buffer (§1.5) and `present(seq, bufferId, layer)`
     targeting the acquired layer (§1.3). Distinct from the base-layer present,
     which keeps omitting `layer`.

3. **Release.**
   - `releaseOverlay(layer)` → `overlay.release` (§1.2).

4. **Observe dismissal.**
   - Deliver `EvOverlayDismissed { layer, reason }` (§2.1) to the app
     (callback/event queue) so it stops presenting into a layer the compositor has
     dropped. The owner must handle `released` / `focus_lost` / `blanked`.

5. **Read input while modal.**
   - While a modal overlay is held, the owner reads controller input through the
     existing input path (`EvInputEvent`, §2.2). No new API beyond what a focused
     app already uses; document that a modal overlay receives input and that
     reserved keys are excluded.

6. **Transition hint on focus/launch.**
   - Allow callers that initiate a focus change (`launch` / `focus`) to attach a
     `TransitionSpec { kind: Cut|Crossfade, duration_ms? }` (§1.4). Absent ⇒
     daemon default. Expose at whatever layer libcube exposes launch/focus (these
     are control verbs, typically used by launcher-style clients rather than a
     plain rendering app).

### Codec / client touch-points (libcube)

- `Codec.cpp`: `encodeOverlayAcquire(id, z?, input?)`,
  `encodeOverlayRelease(id, layer)`; extend `encodePresent` with optional `layer`;
  extend `encodeBufferRegister` with a `format` parameter (RGB565 default,
  ARGB8888 for overlays); extend `encodeLaunch` / `encodeFocus` with an optional
  `transition`; decode `overlay.dismissed` → `EvOverlayDismissed`.
- `Messages.h`: add `EvOverlayDismissed` to the `WireEvent` variant.
- `ControlPlaneClient.{h,cpp}`: request/response correlation for acquire (parse
  `result.layer`) and release; present-with-layer plumbing.
- Test: `tests/integration/ClientOverlay_test.cpp` using the fake-cubed pattern
  from `tests/integration/RemoteBackend_test.cpp` / `LocalBackend_test.cpp` —
  assert the exact JSON above is emitted and the `overlay.dismissed` / `EPERM`
  shapes decode correctly.

---

## 5. Hard rules

- Do not emit any request field not listed here — `deny_unknown_fields` on
  `Request` and `TransitionSpec`.
- Omit optional fields entirely when unset (serde `skip_serializing_if`); do not
  emit `null`.
- Wire tokens are exact and case-sensitive: `"overlay.acquire"`,
  `"overlay.release"`, `"overlay.dismissed"`, `"none"`, `"modal"`, `"cut"`,
  `"crossfade"`, `"ARGB8888"`, `"RGB565"`, `"released"`, `"focus_lost"`,
  `"blanked"`, `"EPERM"`.
- Keep libcube and cubekit feature-symmetric.
- If a shape is genuinely ambiguous, consult the cube-proto serde derives and
  `wire_roundtrip.rs` at rev b2d9dc4 — they are the contract — and `spec_flag`
  rather than guess.
</content>
</invoke>
