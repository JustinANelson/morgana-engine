#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/server/MorganaServerRuntime.hpp"
#include "morgana/server/MorganaTcpServer.hpp"
#include "morgana/server/ServerMain.hpp"
#include "morgana/server/ServerTls.hpp"
#include "morgana/server/WebClientHttpHandler.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
namespace fs = std::filesystem;

json runPhase4bOracle(const json& req) {
    using namespace morgana::server;
    using namespace morgana::persistence;
    json res = json::object();

    if (req.contains("cliArgs")) {
        std::vector<std::string> args;
        for (const auto& a : req["cliArgs"]) args.push_back(a.get<std::string>());
        const auto opts = parseServerArgs(args, std::nullopt, false, false);
        res["cli"] = json{
            {"port", opts.port},
            {"dataDir", opts.dataDir.string()},
            {"web", opts.web},
            {"devLogin", opts.devLogin},
            {"adminPort", opts.adminPort.has_value() ? json(*opts.adminPort) : json(nullptr)},
            {"wsPort", opts.wsPort.has_value() ? json(*opts.wsPort) : json(nullptr)},
            {"gui", opts.gui},
            {"exitOnStdinEof", opts.exitOnStdinEof},
        };
    }

    if (req.contains("assetBaseCases")) {
        json out = json::array();
        for (const auto& c : req["assetBaseCases"]) {
            std::optional<AssetsConfig> ac;
            if (c.contains("baseUrl") && !c["baseUrl"].is_null()) {
                AssetsConfig cfg;
                cfg.baseUrl = c["baseUrl"].get<std::string>();
                ac = cfg;
            }
            std::optional<int> ws;
            if (c.contains("wsPort") && !c["wsPort"].is_null()) ws = c["wsPort"].get<int>();
            const auto url = MorganaServerRuntime::resolveAssetBaseUrl(ac, ws, nullptr);
            out.push_back(url.has_value() ? json(*url) : json(nullptr));
        }
        res["assetBaseUrls"] = std::move(out);
    }

    if (req.contains("webRoot")) {
        web::WebClientHttpHandler h(fs::path(req["webRoot"].get<std::string>()));
        json resolved = json::object();
        for (const auto& p : req["webPaths"]) {
            const std::string uri = p.get<std::string>();
            const auto r = h.resolve(uri);
            resolved[uri] = r.has_value();
        }
        json types = json::object();
        for (const auto& n : req["mimeNames"]) {
            const std::string name = n.get<std::string>();
            types[name] = web::WebClientHttpHandler::contentType(name);
        }
        res["webResolved"] = std::move(resolved);
        res["mimeTypes"] = std::move(types);
    }

    if (req.contains("generateCert")) {
        const auto id = tls::SelfSignedCertificates::generate("ParityWorld");
        res["cert"] = json{
            {"pem", id.certPem},
            {"fingerprint", id.fingerprint},
        };
    }

    if (req.contains("floodCheck")) {
        RawFloodGuard g;
        int allowed = 0;
        for (int i = 0; i < RawFloodGuard::kMaxPerSecond + 5; ++i) {
            if (g.allow(1'000'000'000LL)) ++allowed;
        }
        const bool resetOk = g.allow(2'100'000'000LL);
        res["flood"] = json{{"allowed", allowed}, {"resetOk", resetOk}};
    }

    return res;
}
