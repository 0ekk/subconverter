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
- Import links can also be lines of a subscription's content. `explodeSub`
  sends such a line to `addNestedSubNodes`, the path `sub://` lines already
  use, and `addNodes` unwraps it. The prefix list lives in one place,
  `isInstallConfigLink` in `src/utils/network.h`.

## Implementation record

### Impact

- `url=` accepts the three import-link forms.
- Lines of a subscription's content can be import links; each is fetched as a
  nested subscription (same 3-level depth cap as `sub://`).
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

### Known limit: the wrapped URL must be encoded

`getUrlArg` ends the `url` value at the first `&`, so a raw
`clash://install-config?url=https://host/sub?token=a&flag=b` fetches
`https://host/sub?token=a`. When the import link is passed in subconverter's
own `url=` parameter, the whole link must be encoded once more. Live check
with `provider.yaml?token=<case>&flag=meta`:

| Inner URL | Whole link in `/sub?url=` | Fetched |
|---|---|---|
| encoded | encoded | `/provider.yaml?token=A&flag=meta` |
| raw | encoded | `/provider.yaml?token=B` (truncated) |
| encoded | raw | nothing |
| raw | raw | nothing |
| raw, no `&` | encoded | `/provider.yaml?token=E` |

### Import links inside subscription content

Before the change, a base64 subscription with an `ss://` line, a
`clash://install-config` line and a `sub://` line returned the `ss://` and
`sub://` nodes; the `clash://` line was ignored (no request in the log).
After the change, a base64 subscription with these lines:

| Line | Fetched |
|---|---|
| `clash://install-config?url=<encoded provider.yaml?token=C&flag=meta>&name=a` | `/provider.yaml?token=C&flag=meta` |
| `mihomo://install-config?url=<encoded provider.yaml?token=M&flag=meta>` | `/provider.yaml?token=M&flag=meta` |
| `clash://install-config?url=<raw provider.yaml?token=R&flag=meta>&name=raw` | `/provider.yaml?token=R` (truncated) |

returned the `ss://` node plus each fetched provider's nodes.
