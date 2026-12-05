#include "pqbackup.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <openssl/rand.h>
#include <openssl/x509.h>

namespace {
std::optional<QByteArray> openssl(const QString &program, const QStringList &args, const QByteArray &input)
{
    QProcess process;
    process.start(program, args);
    if (!process.waitForStarted() || process.write(input) != input.size()) return std::nullopt;
    process.closeWriteChannel();
    if (!process.waitForFinished(30000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return std::nullopt;
    return process.readAllStandardOutput();
}
QByteArray publicOwner(const QByteArray &der)
{
    const auto header = QByteArray::fromHex("308207b2300b0609608648016503040312038207a100");
    if (!der.startsWith(header) || der.size() != header.size() + 1952) return {};
    return QCryptographicHash::hash(QByteArrayView(der).sliced(header.size()), QCryptographicHash::Sha3_256);
}
bool interop(const QString &program, const QByteArray &secret)
{
    using namespace cath_pq_backup;
    QTemporaryDir dir;
    auto native = create(secret);
    if (!dir.isValid() || !native) return false;
    const auto nativePath = dir.filePath("native-encrypted.p8");
    if (!saveNewLocal(nativePath, *native)) return false;
    const auto publicKey = [&](const QString &path, const QString &format) {
        return openssl(program, {"pkey","-in",path,"-inform",format,"-passin","stdin","-pubout","-outform","DER"},
                       secret + '\n');
    };
    const auto fromNative = publicKey(nativePath, "DER");
    if (!fromNative || publicOwner(*fromNative) != native->pins.owner) return false;

    const auto cliPath = dir.filePath("cli-encrypted.pem");
    if (!openssl(program, {"genpkey","-algorithm","ML-DSA-65","-aes-256-cbc","-pass","stdin","-out",cliPath},
                 secret + '\n')) return false;
    const auto fromCli = publicKey(cliPath, "PEM");
    const auto encrypted = openssl(program, {"pkcs8","-topk8","-in",cliPath,"-passin","stdin","-passout","stdin",
           "-outform","DER","-v2","aes-256-cbc","-v2prf","hmacWithSHA256","-iter","600000","-saltlen","16"},
           secret + '\n' + secret + '\n');
    if (!fromCli || !encrypted) return false;
    return bool(restore(*encrypted, {publicOwner(*fromCli), QCryptographicHash::hash(*encrypted, QCryptographicHash::Sha256)}, secret));
}
bool check(bool ok, const char *reason)
{
    if (!ok) qCritical("%s", reason);
    return ok;
}
bool exercise(const QByteArray &secret)
{
    using namespace cath_pq_backup;
    QTemporaryDir dir;
    auto backup = create(secret);
    if (!check(dir.isValid() && backup.has_value(), "ML-DSA backup creation failed")) return false;
    const auto file = dir.filePath("cold-copy.p8");
    if (!check(saveNewLocal(file, *backup) && !saveNewLocal(file, *backup), "new-only backup export failed")) return false;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const auto stored = f.readAll();
    auto recovered = restore(stored, backup->pins, secret);
    if (!check(bool(recovered), "restoration failed")) return false;
    auto wrongOwner = backup->pins;
    wrongOwner.owner[0] ^= 1;
    auto damaged = stored;
    damaged.back() ^= 1;
    auto trailing = stored + "X";
    auto trailingPins = backup->pins;
    trailingPins.fileHash = QCryptographicHash::hash(trailing, QCryptographicHash::Sha256);
    if (!check(!restore(damaged, backup->pins, secret) && !restore(stored, wrongOwner, secret) &&
               !restore(trailing, trailingPins, secret) && !restore(stored, backup->pins, QByteArray(64, 'x')) &&
               !create("short").has_value(), "invalid credentials or archive accepted")) return false;
    const QByteArray junk("unencrypted-input");
    Backup invalid{junk, {backup->pins.owner, QCryptographicHash::hash(junk, QCryptographicHash::Sha256)}};
    if (!check(!saveNewLocal(dir.filePath("reject.p8"), invalid), "non-encrypted input was exported")) return false;
    // Verify both the recovered private component and its public counterpart.
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> signer(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> verifier(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    const unsigned char challenge[] = "CATH-PQ-BACKUP/RECOVERY-PROOF";
    size_t size = 0;
    if (!signer || !verifier || EVP_DigestSignInit_ex(signer.get(), nullptr, nullptr, nullptr, nullptr,
            recovered.get(), nullptr) != 1 || EVP_DigestSign(signer.get(), nullptr, &size, challenge, sizeof(challenge)) != 1)
        return false;
    QByteArray signature(size, Qt::Uninitialized);
    if (EVP_DigestSign(signer.get(), reinterpret_cast<unsigned char *>(signature.data()), &size,
                       challenge, sizeof(challenge)) != 1 ||
        EVP_DigestVerifyInit_ex(verifier.get(), nullptr, nullptr, nullptr, nullptr, recovered.get(), nullptr) != 1)
        return false;
    return check(EVP_DigestVerify(verifier.get(), reinterpret_cast<const unsigned char *>(signature.constData()), size,
                                  challenge, sizeof(challenge)) == 1, "recovered ML-DSA signature invalid");
}
}
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QByteArray entropy(32, Qt::Uninitialized);
    if (RAND_priv_bytes(reinterpret_cast<unsigned char *>(entropy.data()), entropy.size()) != 1) return 1;
    auto secret = entropy.toHex();
    OPENSSL_cleanse(entropy.data(), entropy.size());
    const bool ok = argc == 1 ? exercise(secret) :
        argc == 3 && app.arguments().at(1) == "--interop" && interop(app.arguments().at(2), secret);
    OPENSSL_cleanse(secret.data(), secret.size());
    return ok ? 0 : 1;
}
