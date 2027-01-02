#include "morgana/server/ServerTlsInternal.hpp"
#include "morgana/protocol/ServerIdentity.hpp"

#include <mbedtls/debug.h>
#include <mbedtls/error.h>
#include <mbedtls/oid.h>
#include <mbedtls/rsa.h>
#include <mbedtls/threading.h>
#include <psa/crypto.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#else
#include <unistd.h>
#endif

namespace morgana::server::tls {

namespace {

namespace fs = std::filesystem;

#if defined(_WIN32) && defined(MBEDTLS_THREADING_ALT)
void winMutexInit(mbedtls_threading_mutex_t* mutex) {
    if (!mutex) return;
    InitializeCriticalSection(&mutex->cs);
    mutex->valid = 1;
}

void winMutexFree(mbedtls_threading_mutex_t* mutex) {
    if (!mutex || !mutex->valid) return;
    DeleteCriticalSection(&mutex->cs);
    mutex->valid = 0;
}

int winMutexLock(mbedtls_threading_mutex_t* mutex) {
    if (!mutex || !mutex->valid) return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
    EnterCriticalSection(&mutex->cs);
    return 0;
}

int winMutexUnlock(mbedtls_threading_mutex_t* mutex) {
    if (!mutex || !mutex->valid) return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
    LeaveCriticalSection(&mutex->cs);
    return 0;
}
#endif

void ensurePsaInit() {
    static std::once_flag once;
    std::call_once(once, []() {
#if defined(_WIN32) && defined(MBEDTLS_THREADING_ALT)
        mbedtls_threading_set_alt(&winMutexInit, &winMutexFree, &winMutexLock, &winMutexUnlock);
#endif
        (void)psa_crypto_init();
    });
}

void tlsDebugLog(void* /*ctx*/, int level, const char* file, int line, const char* str) {
    std::fprintf(stderr, "[TLS dbg %d] %s:%d: %s", level, file, line, str);
}

std::string mbedError(int code) {
    char buf[256] = {};
    mbedtls_strerror(code, buf, sizeof(buf));
    return std::string(buf) + " (" + std::to_string(code) + ")";
}

std::string formatAsn1Utc(std::time_t t) {
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d%02d",
                  utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                  utc.tm_hour, utc.tm_min, utc.tm_sec);
    return std::string(buf);
}

std::string formatNotAfter(const mbedtls_x509_time& t) {
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  t.year, t.mon, t.day, t.hour, t.min, t.sec);
    return std::string(buf);
}

void appendDerLen(std::vector<uint8_t>& out, size_t len) {
    if (len < 128) {
        out.push_back(static_cast<uint8_t>(len));
    } else if (len < 256) {
        out.push_back(0x81);
        out.push_back(static_cast<uint8_t>(len));
    } else {
        out.push_back(0x82);
        out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(len & 0xFF));
    }
}

void appendSanEntry(std::vector<uint8_t>& body, uint8_t tag, const uint8_t* data, size_t len) {
    body.push_back(tag);
    appendDerLen(body, len);
    body.insert(body.end(), data, data + len);
}

std::string localHostName() {
#ifdef _WIN32
    WSADATA wsa{};
    const bool wsaOk = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    char buf[256] = {};
    const int rc = ::gethostname(buf, sizeof(buf));
    if (wsaOk) WSACleanup();
    return (rc == 0) ? std::string(buf) : std::string{};
#else
    char buf[256] = {};
    if (::gethostname(buf, sizeof(buf)) == 0) {
        buf[sizeof(buf) - 1] = '\0';
        return std::string(buf);
    }
    return {};
#endif
}

std::vector<uint8_t> buildSanExtensionDer() {
    std::vector<uint8_t> body;
    const std::string localhost = "localhost";
    appendSanEntry(body, 0x82, reinterpret_cast<const uint8_t*>(localhost.data()), localhost.size());
    const uint8_t ipv4[4] = {127, 0, 0, 1};
    appendSanEntry(body, 0x87, ipv4, sizeof(ipv4));
    const uint8_t ipv6[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    appendSanEntry(body, 0x87, ipv6, sizeof(ipv6));
    const std::string host = localHostName();
    if (!host.empty() && host != "localhost") {
        appendSanEntry(body, 0x82, reinterpret_cast<const uint8_t*>(host.data()), host.size());
    }
    std::vector<uint8_t> seq;
    seq.push_back(0x30);
    appendDerLen(seq, body.size());
    seq.insert(seq.end(), body.begin(), body.end());
    return seq;
}

std::string readFileString(const fs::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) throw TlsSetupException("Cannot open TLS file '" + path.string() + "'");
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

void writeFileAtomic(const fs::path& target, const std::string& content) {
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    const fs::path tmp = target.parent_path() / (target.filename().string() + ".tmp");
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs) throw TlsSetupException("Cannot write TLS file '" + tmp.string() + "'");
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs) throw TlsSetupException("Failed writing TLS file '" + tmp.string() + "'");
    }
    fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(tmp, ec);
        throw TlsSetupException("Cannot finalize TLS file '" + target.string() + "': " + ec.message());
    }
}

struct RngCtx {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    RngCtx() {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
    }
    ~RngCtx() {
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
    }
};

std::string defaultEnv(const std::string& name) {
    const char* v = std::getenv(name.c_str());
    return v ? std::string(v) : std::string{};
}

bool hasEnv(const std::string& name) {
    return std::getenv(name.c_str()) != nullptr;
}

} // namespace

ServerTls::Impl::Impl() {
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_x509_crt_init(&cert);
    mbedtls_pk_init(&key);
    mbedtls_ssl_config_init(&conf);
}

ServerTls::Impl::~Impl() {
    mbedtls_ssl_config_free(&conf);
    mbedtls_pk_free(&key);
    mbedtls_x509_crt_free(&cert);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
}

int ServerTls::Impl::lockedRng(void* ctx, unsigned char* out, size_t len) {
    auto* self = static_cast<Impl*>(ctx);
    std::lock_guard<std::mutex> lock(self->rngMutex);
    return mbedtls_ctr_drbg_random(&self->drbg, out, len);
}

TlsIdentity SelfSignedCertificates::generate(const std::string& commonName) {
    ensurePsaInit();
    RngCtx rng;
    const char* pers = "morgana_self_signed";
    int rc = mbedtls_ctr_drbg_seed(&rng.drbg, mbedtls_entropy_func, &rng.entropy,
                                   reinterpret_cast<const unsigned char*>(pers), std::char_traits<char>::length(pers));
    if (rc != 0) throw TlsSetupException("RNG seed failed: " + mbedError(rc));

    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    mbedtls_x509write_cert crt;
    mbedtls_x509write_crt_init(&crt);
    auto cleanup = [&]() {
        mbedtls_x509write_crt_free(&crt);
        mbedtls_pk_free(&pk);
    };

    try {
        rc = mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA));
        if (rc != 0) throw TlsSetupException("pk_setup failed: " + mbedError(rc));
        rc = mbedtls_rsa_gen_key(mbedtls_pk_rsa(pk), mbedtls_ctr_drbg_random, &rng.drbg, 2048, 65537);
        if (rc != 0) throw TlsSetupException("RSA-2048 keygen failed: " + mbedError(rc));

        mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&crt, &pk);
        mbedtls_x509write_crt_set_issuer_key(&crt, &pk);

        std::string safeCn = commonName.empty() ? "Morgana World" : commonName;
        for (char& c : safeCn) {
            if (c == ',' || c == '=' || c == '\r' || c == '\n') c = ' ';
        }
        const std::string dn = "CN=" + safeCn;
        if ((rc = mbedtls_x509write_crt_set_subject_name(&crt, dn.c_str())) != 0) {
            throw TlsSetupException("set_subject_name failed: " + mbedError(rc));
        }
        if ((rc = mbedtls_x509write_crt_set_issuer_name(&crt, dn.c_str())) != 0) {
            throw TlsSetupException("set_issuer_name failed: " + mbedError(rc));
        }

        uint8_t serial[8] = {};
        if ((rc = mbedtls_ctr_drbg_random(&rng.drbg, serial, sizeof(serial))) != 0) {
            throw TlsSetupException("serial RNG failed: " + mbedError(rc));
        }
        serial[0] = static_cast<uint8_t>((serial[0] & 0x7F) | 0x01);
        if ((rc = mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial))) != 0) {
            throw TlsSetupException("set_serial_raw failed: " + mbedError(rc));
        }

        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        const auto notBefore = formatAsn1Utc(now - 24LL * 3600);
        const auto notAfter = formatAsn1Utc(now + static_cast<std::time_t>(kValidYears) * 365 * 24 * 3600);
        if ((rc = mbedtls_x509write_crt_set_validity(&crt, notBefore.c_str(), notAfter.c_str())) != 0) {
            throw TlsSetupException("set_validity failed: " + mbedError(rc));
        }
        if ((rc = mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1)) != 0) {
            throw TlsSetupException("set_basic_constraints failed: " + mbedError(rc));
        }
        if ((rc = mbedtls_x509write_crt_set_key_usage(
                 &crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE | MBEDTLS_X509_KU_KEY_ENCIPHERMENT)) != 0) {
            throw TlsSetupException("set_key_usage failed: " + mbedError(rc));
        }
        const auto sanDer = buildSanExtensionDer();
        if ((rc = mbedtls_x509write_crt_set_extension(
                 &crt, MBEDTLS_OID_SUBJECT_ALT_NAME, MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME),
                 0, sanDer.data(), sanDer.size())) != 0) {
            throw TlsSetupException("set SAN failed: " + mbedError(rc));
        }

        std::array<unsigned char, 4096> certPemBuf{};
        if ((rc = mbedtls_x509write_crt_pem(&crt, certPemBuf.data(), certPemBuf.size(),
                                           mbedtls_ctr_drbg_random, &rng.drbg)) != 0) {
            throw TlsSetupException("crt_pem failed: " + mbedError(rc));
        }
        std::array<unsigned char, 4096> keyPemBuf{};
        if ((rc = mbedtls_pk_write_key_pem(&pk, keyPemBuf.data(), keyPemBuf.size())) != 0) {
            throw TlsSetupException("write_key_pem failed: " + mbedError(rc));
        }
        std::array<unsigned char, 4096> derBuf{};
        const int derLen = mbedtls_x509write_crt_der(&crt, derBuf.data(), derBuf.size(),
                                                      mbedtls_ctr_drbg_random, &rng.drbg);
        if (derLen <= 0) throw TlsSetupException("crt_der failed: " + mbedError(derLen));

        TlsIdentity id;
        id.certPem = reinterpret_cast<const char*>(certPemBuf.data());
        id.keyPem = reinterpret_cast<const char*>(keyPemBuf.data());
        id.certDer.assign(derBuf.end() - derLen, derBuf.end());
        id.fingerprint = protocol::tls::Fingerprint::ofDer(id.certDer);

        mbedtls_x509_crt parsed;
        mbedtls_x509_crt_init(&parsed);
        if (mbedtls_x509_crt_parse_der(&parsed, id.certDer.data(), id.certDer.size()) == 0) {
            id.notAfterUtc = formatNotAfter(parsed.valid_to);
        }
        mbedtls_x509_crt_free(&parsed);
        cleanup();
        return id;
    } catch (...) {
        cleanup();
        throw;
    }
}

TlsIdentity SelfSignedCertificates::loadOrCreate(const fs::path& dir) {
    const fs::path file = dir / kAutoFileName;
    std::error_code ec;
    if (fs::is_regular_file(file, ec)) {
        return load(file, "");
    }
    const auto id = generate();
    writeFileAtomic(file, id.certPem + id.keyPem);
    return id;
}

TlsIdentity SelfSignedCertificates::load(const fs::path& file, const std::string& password) {
    ensurePsaInit();
    const std::string pem = readFileString(file);
    RngCtx rng;
    const char* pers = "morgana_tls_load";
    int rc = mbedtls_ctr_drbg_seed(&rng.drbg, mbedtls_entropy_func, &rng.entropy,
                                   reinterpret_cast<const unsigned char*>(pers), std::char_traits<char>::length(pers));
    if (rc != 0) throw TlsSetupException("RNG seed failed: " + mbedError(rc));

    mbedtls_x509_crt cert;
    mbedtls_pk_context key;
    mbedtls_x509_crt_init(&cert);
    mbedtls_pk_init(&key);
    auto cleanup = [&]() {
        mbedtls_pk_free(&key);
        mbedtls_x509_crt_free(&cert);
    };

    try {
        rc = mbedtls_x509_crt_parse(&cert, reinterpret_cast<const unsigned char*>(pem.c_str()), pem.size() + 1);
        if (rc != 0) {
            throw TlsSetupException("Cannot read certificate in '" + file.string() + "': " + mbedError(rc));
        }
        const unsigned char* pwdPtr = password.empty()
            ? nullptr
            : reinterpret_cast<const unsigned char*>(password.data());
        const size_t pwdLen = password.size();
        rc = mbedtls_pk_parse_key(&key, reinterpret_cast<const unsigned char*>(pem.c_str()), pem.size() + 1,
                                  pwdPtr, pwdLen, mbedtls_ctr_drbg_random, &rng.drbg);
        if (rc != 0) {
            throw TlsSetupException("Cannot read private key in '" + file.string() + "' (wrong password or invalid PEM): " + mbedError(rc));
        }
        if (cert.raw.p == nullptr || cert.raw.len == 0) {
            throw TlsSetupException("Certificate file '" + file.string() + "' has no X.509 certificate");
        }
        TlsIdentity id;
        id.certPem = pem;
        id.keyPem = pem;
        id.certDer.assign(cert.raw.p, cert.raw.p + cert.raw.len);
        id.fingerprint = protocol::tls::Fingerprint::ofDer(id.certDer);
        id.notAfterUtc = formatNotAfter(cert.valid_to);
        cleanup();
        return id;
    } catch (...) {
        cleanup();
        throw;
    }
}

ServerTls::ServerTls(persistence::TlsMode mode, TlsIdentity identity, std::unique_ptr<Impl> impl)
    : mode_(mode), identity_(std::move(identity)), impl_(std::move(impl)) {}

ServerTls::~ServerTls() = default;

std::shared_ptr<ServerTls> ServerTls::load(
    const fs::path& dataDir,
    const std::optional<persistence::TlsConfig>& config,
    persistence::TlsMode defaultMode,
    const std::function<std::optional<std::string>(const std::string&)>& env
) {
    persistence::TlsMode mode = defaultMode;
    if (config.has_value()) {
        const auto parsed = persistence::tlsModeFromKey(config->mode);
        if (!parsed.has_value()) {
            throw TlsSetupException("Unknown tls.mode '" + config->mode + "' (expected off, optional, required, or remote)");
        }
        mode = *parsed;
    }
    if (mode == persistence::TlsMode::OFF) return nullptr;

    TlsIdentity identity;
    if (config.has_value() && !config->keystore.empty()) {
        const fs::path file = dataDir / config->keystore;
        std::error_code ec;
        if (!fs::is_regular_file(file, ec)) {
            throw TlsSetupException("tls.keystore '" + file.string() + "' does not exist");
        }
        std::string password;
        if (!config->passwordEnv.empty()) {
            if (env) {
                const auto val = env(config->passwordEnv);
                if (!val.has_value()) {
                    throw TlsSetupException("Environment variable " + config->passwordEnv + " (the keystore password) is not set");
                }
                password = *val;
            } else {
                if (!hasEnv(config->passwordEnv)) {
                    throw TlsSetupException("Environment variable " + config->passwordEnv + " (the keystore password) is not set");
                }
                password = defaultEnv(config->passwordEnv);
            }
        }
        identity = SelfSignedCertificates::load(file, password);
    } else {
        identity = SelfSignedCertificates::loadOrCreate(dataDir / "tls");
    }

    ensurePsaInit();
    auto impl = std::make_unique<Impl>();
    const char* pers = "morgana_server_tls";
    int rc = mbedtls_ctr_drbg_seed(&impl->drbg, mbedtls_entropy_func, &impl->entropy,
                                   reinterpret_cast<const unsigned char*>(pers), std::char_traits<char>::length(pers));
    if (rc != 0) throw TlsSetupException("TLS RNG seed failed: " + mbedError(rc));

    rc = mbedtls_x509_crt_parse_der(&impl->cert, identity.certDer.data(), identity.certDer.size());
    if (rc != 0) throw TlsSetupException("Cannot parse TLS certificate DER: " + mbedError(rc));

    std::string keyPassword;
    if (config.has_value() && !config->keystore.empty() && !config->passwordEnv.empty()) {
        keyPassword = env ? env(config->passwordEnv).value_or("") : defaultEnv(config->passwordEnv);
    }
    const unsigned char* pwdPtr = keyPassword.empty()
        ? nullptr
        : reinterpret_cast<const unsigned char*>(keyPassword.data());
    rc = mbedtls_pk_parse_key(
        &impl->key,
        reinterpret_cast<const unsigned char*>(identity.keyPem.c_str()),
        identity.keyPem.size() + 1,
        pwdPtr, keyPassword.size(),
        &Impl::lockedRng, impl.get()
    );
    if (rc != 0) throw TlsSetupException("Cannot parse TLS private key: " + mbedError(rc));

    rc = mbedtls_ssl_config_defaults(&impl->conf, MBEDTLS_SSL_IS_SERVER,
                                     MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc != 0) throw TlsSetupException("Cannot configure TLS defaults: " + mbedError(rc));

    mbedtls_ssl_conf_rng(&impl->conf, &Impl::lockedRng, impl.get());
    if (std::getenv("MORGANA_TLS_DEBUG") != nullptr) {
        mbedtls_debug_set_threshold(3);
        mbedtls_ssl_conf_dbg(&impl->conf, tlsDebugLog, nullptr);
    }
    mbedtls_ssl_conf_min_tls_version(&impl->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&impl->conf, MBEDTLS_SSL_VERSION_TLS1_3);
    mbedtls_ssl_conf_ca_chain(&impl->conf, impl->cert.next, nullptr);
    rc = mbedtls_ssl_conf_own_cert(&impl->conf, &impl->cert, &impl->key);
    if (rc != 0) throw TlsSetupException("Cannot install TLS certificate/key: " + mbedError(rc));

    return std::shared_ptr<ServerTls>(new ServerTls(mode, std::move(identity), std::move(impl)));
}

int runTlsCommand(
    const fs::path& dataDir,
    const std::string& publicHost,
    int port,
    std::ostream& out,
    std::ostream& err
) {
    try {
        const auto config = persistence::ServerConfig::load(dataDir).tls;
        persistence::TlsMode mode = persistence::TlsMode::OFF;
        if (config.has_value()) {
            const auto parsed = persistence::tlsModeFromKey(config->mode);
            if (!parsed.has_value()) {
                err << "Unknown tls.mode '" << config->mode << "'\n";
                return 1;
            }
            mode = *parsed;
        }
        out << "TLS mode: " << persistence::tlsModeKey(mode)
            << (config.has_value() ? "" : " (no tls section in server.json)") << "\n";
        const auto tls = ServerTls::load(
            dataDir, config,
            mode == persistence::TlsMode::OFF ? persistence::TlsMode::REQUIRED : mode
        );
        if (!tls) {
            err << "TLS context could not be initialized.\n";
            return 1;
        }
        out << "Certificate fingerprint (SHA-256): " << protocol::tls::Fingerprint::display(tls->fingerprint()) << "\n";
        out << "Valid until: " << tls->notAfterUtc() << "\n";
        if (!publicHost.empty()) {
            protocol::tls::InviteCode invite{publicHost, port, tls->fingerprint()};
            out << "Invite code: " << invite.format() << "\n";
        } else {
            out << "Invite code: morgana://<your-address>:" << port << "#fp=" << tls->fingerprint()
                << "   (or pass --host <address>)\n";
        }
        if (mode == persistence::TlsMode::OFF) {
            out << "Note: TLS is still OFF. Set \"tls\": { \"mode\": \"required\" } in server.json to use this certificate.\n";
        }
        return 0;
    } catch (const std::exception& e) {
        err << "TLS setup failed: " << e.what() << "\n";
        return 1;
    }
}

} // namespace morgana::server::tls
