#include "pqbackupandroidio.h"
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>

namespace cath_pq_backup {
namespace {
constexpr char helper[] = "eu/lajkto/cathwallet/PqBackupDocuments";
constexpr qsizetype maxDocumentBytes = 64 * 1024;

bool isDocument(const QUrl &url)
{
    return url.isValid() && url.scheme() == QStringLiteral("content") && !url.host().isEmpty();
}
}

bool exportAndroidNewDocument(const QUrl &destination, const QByteArray &encrypted)
{
    if (!isDocument(destination) || encrypted.isEmpty() || encrypted.size() > maxDocumentBytes)
        return false;
    const auto context = QNativeInterface::QAndroidApplication::context();
    const auto uri = QJniObject::fromString(destination.toString(QUrl::FullyEncoded));
    QJniEnvironment env;
    const auto bytes = QJniObject::fromLocalRef(env->NewByteArray(jsize(encrypted.size())));
    if (env.checkAndClearExceptions(QJniEnvironment::OutputMode::Silent) || !bytes.isValid())
        return false;
    env->SetByteArrayRegion(bytes.object<jbyteArray>(), 0, jsize(encrypted.size()),
                            reinterpret_cast<const jbyte *>(encrypted.constData()));
    if (env.checkAndClearExceptions(QJniEnvironment::OutputMode::Silent))
        return false;
    return QJniObject::callStaticMethod<jboolean>(helper, "writeNew",
        "(Landroid/content/Context;Ljava/lang/String;[B)Z", context.object(), uri.object(), bytes.object());
}

std::optional<QByteArray> readAndroidDocument(const QUrl &source, qsizetype maxBytes)
{
    if (!isDocument(source) || maxBytes <= 0 || maxBytes > maxDocumentBytes)
        return std::nullopt;
    const auto context = QNativeInterface::QAndroidApplication::context();
    const auto uri = QJniObject::fromString(source.toString(QUrl::FullyEncoded));
    const auto bytes = QJniObject::callStaticObjectMethod(helper, "read",
        "(Landroid/content/Context;Ljava/lang/String;I)[B", context.object(), uri.object(), jint(maxBytes));
    if (!bytes.isValid())
        return std::nullopt;
    QJniEnvironment env;
    const auto array = bytes.object<jbyteArray>();
    const auto size = env->GetArrayLength(array);
    if (size <= 0 || size > maxBytes)
        return std::nullopt;
    QByteArray result(size, Qt::Uninitialized);
    env->GetByteArrayRegion(array, 0, size, reinterpret_cast<jbyte *>(result.data()));
    if (env.checkAndClearExceptions(QJniEnvironment::OutputMode::Silent))
        return std::nullopt;
    return result;
}
}
