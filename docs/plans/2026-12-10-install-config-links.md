# Client import links: `clash://` and `mihomo://install-config`

## Plan

### Rationale

Subscriptions are often shared as client import links, such as
`clash://install-config?url=<encoded URL>&name=<name>` (Clash Verge, FlClash,
mihomo-party) or `mihomo://install-config?url=<encoded URL>`. `addNodes`
only unwrapped `surge:///install-config`; the other forms failed with
"No valid link found".

### Decisions

- In `addNodes` (`src/generator/config/nodemanip.cpp`), unwrap
  `surge:///install-config`, `clash://install-config` and
  `mihomo://install-config` to the URL-decoded `url` argument before the
  link type is detected.
- The unwrapped value then goes through normal detection instead of being
  forced onto the subscription path. A local file path still requires
  authorization, like any local path passed directly.
- The surge-only unwrap inside the `SUB` case is removed; the early unwrap
  covers it.

## Implementation record

### Impact

- `url=` accepts the three import-link forms.
- `surge:///install-config` with an http(s) `url` behaves as before.

### Verification

Before the change, `clash://install-config?url=...` returned
"No nodes were found!". After the change, live `/sub?target=clash&list=true`
against a local HTTP server:

| `url` | Nodes |
|---|---|
| `clash://install-config?url=<provider.yaml>&name=test` | vless-reality, tuic1 |
| `mihomo://install-config?url=<provider.yaml>` | vless-reality, tuic1 |
| `surge:///install-config?url=<provider.yaml>` (regression) | vless-reality, tuic1 |
| `clash://install-config?url=<main.yaml with providers>` | all 6 nodes |
