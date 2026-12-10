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

// Stands in for the network: http proxy-providers reach this through the nested subscription fetch.
int addNodes(std::string link, std::vector<Proxy> &nodes, int, parse_settings &) {
    if (link == REMOTE_URL) {
        Proxy node;
        node.Type = ProxyType::Shadowsocks;
        node.Remark = "remote-ss";
        nodes.push_back(node);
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
  file-p:
    type: file
    path: ./providers/local.yaml
rules:
  - MATCH,DIRECT
)";
    std::vector<Proxy> nodes;
    explodeConfContent(config, nodes);
    if (nodes.size() != 3)
        return fail("expected 3 nodes, got " + std::to_string(nodes.size()));
    if (nodes[0].Remark != "direct-ss")
        return fail("expected direct-ss first, got " + nodes[0].Remark);
    if (nodes[1].Remark != "inline-ss" || nodes[1].Group != "inline-p")
        return fail("expected inline-ss in group inline-p, got " + nodes[1].Remark + " / " + nodes[1].Group);
    if (nodes[2].Remark != "remote-ss" || nodes[2].Group != "http-p")
        return fail("expected remote-ss in group http-p, got " + nodes[2].Remark + " / " + nodes[2].Group);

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
