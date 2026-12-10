# Clash/mihomo subscriptions: expand `proxy-providers`

## Plan

### Rationale

mihomo configs can list nodes under `proxy-providers` instead of, or in
addition to, `proxies` (https://wiki.metacubex.one/en/config/proxy-providers/).
subconverter only read `proxies`/`Proxy`, so nodes behind providers were
dropped, and a config with providers only returned "No nodes were found!".

### Decisions

- Parse in `explodeSub` (`src/parser/subparser.cpp`), in the existing Clash
  branch. Detection now also triggers on `proxy-providers:`.
- `extractClashProxySections` keeps the existing approach of loading only the
  top-level proxy sections (so YAML errors in rules or scripts cannot break
  parsing) and adds the `proxy-providers` block. When no block-style section
  is found, the whole content is loaded, as before. The input string is no
  longer overwritten, so later format fallbacks see the original content.
- Provider types:
  - `inline`: `payload` goes through `explodeClash`.
  - `http`: `url` is fetched through the same path as `sub://` links
    (`addNestedSubNodes` → `addNodes`), so Clash YAML, base64 link lists and
    every other supported format work.
  - `file` and any other type: skipped with a warning; `path` refers to the
    publisher's disk.
- Nodes from a provider get `Group = <provider name>`, so `!!GROUP=<name>`
  filters select them.
- `filter` and `exclude-filter` follow mihomo's `NewProxiesParser`
  (`adapter/provider/provider.go`): both are backtick-separated regex lists
  matched against node names. Kept nodes are ordered by filter pattern, a
  match on any exclude pattern drops the node, and repeated names within a
  provider are dropped (mihomo does this even without a filter). An invalid
  regex skips the provider, as mihomo refuses to load it. Patterns run on
  PCRE2 (`regFind`) instead of Go's regexp2.
- A provider that fails (download error, bad YAML) logs a warning; the other
  providers are still expanded.
- `addNestedSubNodes` takes over the body of `explodeSubLink` and caps nested
  fetches at 3 levels with a thread-local counter. This also stops the
  unbounded recursion a self-referencing `sub://` link could cause.

### Not supported

- Provider `exclude-type` and `override`: nodes are emitted without type
  exclusion or field overrides.
- Provider `header` and `proxy` fields.

## Tech debt

Resolved on 2026-12-11: nested fetches now inherit the proxy and the
client's User-Agent; see "Nested fetches inherit the proxy and User-Agent"
below. The original record:

- What was cut: nested fetches (`sub://` links and http providers) use a
  direct connection and subconverter's default User-Agent. They ignore
  `proxy_subscription` and the request headers that the top-level fetch
  forwards.
- Why: `explodeSub` does not receive `parse_settings`; passing it through
  changes the signatures of `explodeConfContent`/`explodeSub` and their
  callers. The existing `sub://` path already behaved this way.
- Known limit: a deployment that needs `proxy_subscription` to reach the
  provider host cannot download providers. Hosts that choose the response
  format by User-Agent may return another format for providers than for the
  main subscription; both formats parse.
- Replacement: pass `parse_settings` (proxy, request headers) from `addNodes`
  through `explodeConfContent`/`explodeSub` into `addNestedSubNodes`.
- Code marker: `TODO(tech-debt)` above `addNestedSubNodes` in
  `src/parser/subparser.cpp`.

## Implementation record

### Impact

- Clash/mihomo subscriptions with `proxy-providers` now yield the provider
  nodes, after the `proxies` nodes, in provider order.
- Configs with only `proxy-providers` no longer fail.
- `sub://` links behave as before, except that nesting stops at 3 levels.
- Provider `filter` / `exclude-filter` limit and order a provider's nodes as
  mihomo does. Repeated names inside one provider are now dropped, with or
  without a filter.

### Verification

- Baseline before the change: `make -C build` built, and
  `tests/xhttp_vless_parse.cpp` passed.
- New `tests/clash_proxy_providers.cpp` stubs `addNodes` in place of the
  network. It checks that `proxies` + inline + http + file providers give 3
  nodes with the provider names as groups, and that a self-referencing
  provider stops after 3 fetches. Both tests pass after the change. They are
  built by linking the test file with the objects listed in
  `build/CMakeFiles/subconverter.dir/link.txt`, minus `main.cpp.o`,
  `settings.cpp.o` and `nodemanip.cpp.o`, and the same libraries.
- The same test checks filters: ``filter: "JP`HK"`` with
  `exclude-filter: "expire"` yields JP 01, HK 01, HK 02 in that order (the
  repeated HK 01 and the expired node are dropped), `(?i)^REMOTE` on an http
  provider keeps only the matching node, and `filter: "("` skips the
  provider with a warning.
- Live: ran `build/subconverter` against a local HTTP server and requested
  `/sub?target=clash&list=true`:

| Input | Nodes |
|---|---|
| `proxies` (ss) + http YAML provider + http base64 provider + inline provider + file provider | ss1, vless-reality, tuic1, b64-trojan, b64-anytls, inline-hy2; warning for the file provider |
| `proxy-providers` only | vless-reality, tuic1 |
| first input with `include=!!GROUP=my-inline` | inline-hy2 |
| http provider with `filter: "(?i)TUIC"` + inline provider with ``filter: "香港`日本"`` and `exclude-filter: "过期"` | tuic1, then the 香港 node, then the 日本 node; the 美国 and 过期 nodes are dropped |

### Nested fetches inherit the proxy and User-Agent (2026-12-11)

Rationale: some providers pick the response by User-Agent. One answered
subconverter's User-Agent with a 623-byte placeholder config (one socks5 node
at 127.0.0.1) and `clash.meta` / `mihomo` User-Agents with the full config.
An import-link line inside a subscription therefore yielded only the
placeholder node, while the same URL in `url=` worked, because the top-level
fetch forwards the client's headers.

Decisions:

- `explodeConfContent` and `explodeSub` take an optional
  `const parse_settings *parent`. `addNodes` passes its own settings;
  `explodeSub` hands them to `explodeSubLink`, `explodeClashProviders` and
  `addNestedSubNodes`.
- A nested fetch uses the parent's proxy (`proxy_subscription`) and, of the
  client's headers, only `User-Agent`. Nested URLs come from subscription
  content, so cookies or authorization headers sent to subconverter must not
  reach them.
- Without a parent (local files, tests), nested fetches use a direct
  connection and the default User-Agent, as before.

Impact: http providers, `sub://` lines and import-link lines are fetched
through `proxy_subscription` with the client's User-Agent, and each nested
level passes both on.

Verification:

- `tests/clash_proxy_providers.cpp`: without a parent the nested fetch gets no
  headers and no proxy; with a parent holding a proxy, `user-agent: clash.meta`
  and a `Cookie`, it gets the proxy and only `User-Agent: clash.meta`. Both
  tests (`clash_proxy_providers`, `xhttp_vless_parse`) exit 0.
- Live: `build/subconverter` requested with `-A clash.meta` and
  `-H 'Cookie: session=1'` for a base64 subscription with a
  `clash://install-config` line and for a YAML with an http provider; a
  header-echo server saw `User-Agent: clash.meta` and no `Cookie` on both
  nested requests.
- The provider above, fetched through a deployed instance with `url=` (client
  headers forwarded): `clash.meta` and `mihomo/1.19.0` User-Agents returned
  60 nodes; subconverter's own User-Agent returned the single placeholder node.
