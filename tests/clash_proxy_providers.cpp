#include <iostream>
#include <string>
#include <vector>

#include "generator/config/nodemanip.h"
#include "handler/settings.h"
#include "parser/subparser.h"

Settings global;

static const std::string REMOTE_URL = "http://192.0.2.10/sub";
static const std::string LOOP_URL = "http://192.0.2.10/loop";
static const std::string LOOP_YAML = R"(proxy-providers:
  self:
    type: http
    url: http://192.0.2.10/loop
)";
static int loop_fetches = 0;
static string_icase_map forwarded_headers;
static std::string forwarded_proxy;

// Stands in for the network: http proxy-providers reach this through the nested subscription fetch.
int addNodes(std::string link, std::vector<Proxy> &nodes, int, parse_settings &settings) {
    if (link == REMOTE_URL) {
        forwarded_headers = *settings.request_header;
        forwarded_proxy = *settings.proxy;
        for (const char *remark : {"remote-ss", "other-ss"}) {
            Proxy node;
            node.Type = ProxyType::Shadowsocks;
            node.Remark = remark;
            nodes.push_back(node);
        }
        return 0;
    }
    if (link == LOOP_URL) {
        ++loop_fetches;
        explodeConfContent(LOOP_YAML, nodes);
        return 0;
    }
    return -1;
}

static int fail(const std::string &msg) {
    std::cerr << msg << "\n";
    return 1;
}

int main() {
    const std::string config = R"(mixed-port: 7890
proxies:
  - {name: direct-ss, type: ss, server: 192.0.2.1, port: 8388, cipher: aes-128-gcm, password: pw}
proxy-providers:
  inline-p:
    type: inline
    payload:
      - {name: inline-ss, type: ss, server: 192.0.2.2, port: 8388, cipher: aes-128-gcm, password: pw}
  http-p:
    type: http
    url: http://192.0.2.10/sub
    path: ./providers/http-p.yaml
    filter: "(?i)^REMOTE"
  filtered-p:
    type: inline
    filter: "JP`HK"
    exclude-filter: "expire"
    payload:
      - {name: HK 01, type: ss, server: 192.0.2.3, port: 8388, cipher: aes-128-gcm, password: pw}
      - {name: HK 02, type: ss, server: 192.0.2.4, port: 8388, cipher: aes-128-gcm, password: pw}
      - {name: US 01, type: ss, server: 192.0.2.5, port: 8388, cipher: aes-128-gcm, password: pw}
      - {name: JP 01, type: ss, server: 192.0.2.6, port: 8388, cipher: aes-128-gcm, password: pw}
      - {name: HK 01, type: ss, server: 192.0.2.7, port: 8388, cipher: aes-128-gcm, password: pw}
      - {name: HK 03 expire, type: ss, server: 192.0.2.8, port: 8388, cipher: aes-128-gcm, password: pw}
  bad-filter-p:
    type: inline
    filter: "("
    payload:
      - {name: bad-ss, type: ss, server: 192.0.2.9, port: 8388, cipher: aes-128-gcm, password: pw}
  file-p:
    type: file
    path: ./providers/local.yaml
rules:
  - MATCH,DIRECT
)";
    std::vector<Proxy> nodes;
    explodeConfContent(config, nodes);
    std::string got;
    for (const Proxy &x : nodes)
        got += x.Group + "/" + x.Remark + "/" + x.Hostname + ";";
    const std::string expected = std::string(SS_DEFAULT_GROUP) + "/direct-ss/192.0.2.1;"
                                 "inline-p/inline-ss/192.0.2.2;"
                                 "http-p/remote-ss/;"
                                 "filtered-p/JP 01/192.0.2.6;"
                                 "filtered-p/HK 01/192.0.2.3;"
                                 "filtered-p/HK 02/192.0.2.4;";
    if (got != expected)
        return fail("unexpected nodes:\n  got      " + got + "\n  expected " + expected);
    if (!forwarded_headers.empty() || !forwarded_proxy.empty())
        return fail("expected no headers and no proxy for a nested fetch without a parent");

    // Nested fetches keep the parent's proxy and the client's User-Agent, and drop its other headers.
    std::string parent_proxy = "http://192.0.2.99:8080";
    string_icase_map parent_headers{{"user-agent", "clash.meta"}, {"Cookie", "session=1"}};
    parse_settings parent;
    parent.proxy = &parent_proxy;
    parent.request_header = &parent_headers;
    nodes.clear();
    explodeConfContent(config, nodes, &parent);
    const auto ua = forwarded_headers.find("User-Agent");
    if (forwarded_proxy != parent_proxy || forwarded_headers.size() != 1 || ua == forwarded_headers.end() ||
        ua->second != "clash.meta")
        return fail("expected the parent's proxy and only its User-Agent in the nested fetch");

    // A provider that points at itself must stop at the nesting limit instead of recursing forever.
    nodes.clear();
    explodeConfContent(LOOP_YAML, nodes);
    if (loop_fetches != 3)
        return fail("expected 3 nested fetches before the depth limit, got " + std::to_string(loop_fetches));
    if (!nodes.empty())
        return fail("expected no nodes from a self-referencing provider");

    std::cout << "clash proxy-providers test passed\n";
    return 0;
}
