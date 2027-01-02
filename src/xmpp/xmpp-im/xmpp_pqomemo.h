// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <iris/xmpp-im/xmpp_encryption.h>

namespace XMPP {
class Client;
class PqOmemoSession;

// Experimental Monocles profile. One instance per account and local device.
// The caller supplies authenticated local storage and manages identity approval.
class IRIS_EXPORT PqOmemoEncryption final : public EncryptionMethod {
public:
    using Commit = std::function<bool(const QByteArray &)>;
    PqOmemoEncryption(const Jid &owner, EncryptionTrustStorage &trust, Commit commit, QObject *parent = nullptr);
    ~PqOmemoEncryption() override;
    // Pass an empty snapshot only for an explicitly new device.
    bool              setup(const QByteArray &snapshot);
    quint32           deviceId() const;
    QByteArray        fingerprint() const;
    static QByteArray fingerprint(const QDomElement &bundle);
    static QString    namespaceUri();
    static QString    devicesNode();
    static QString    bundlesNode();
    QDomElement       bundle() const;
    // Accept a complete device set, keyed by PEP item id, for one account.
    // No partial delivery or implicit approval of a different identity.
    bool              setBundles(const Jid &owner, const QMap<quint32, QDomElement> &bundles);
    enum class PublicationMode { Check, Rename, Force };
    enum class PublicationStage { CheckBundle, PublishBundle, ReadDevices, PublishDevices };
    struct Publication {
        PublicationMode mode = PublicationMode::Check;
        QString label; // null preserves the published name
        QByteArray receipt; // opaque bundleReceipt from the last successful job for this account
        std::function<void(PublicationStage)> progress;
    };
    EncryptionJob *synchronize(Client *client, const Publication &options);
    EncryptionJob    *publish(Client *client);
#ifdef IRIS_ENABLE_OMEMO
    static bool isValidDeviceLabel(const QString &label);
    // An empty label removes the name. The one-argument overload preserves it.
    EncryptionJob    *publish(Client *client, const QString &label);
#endif
    EncryptionJob    *refresh(Client *client, const Jid &owner);
    // Reuse the validated device list returned by a successful publication.
    EncryptionJob *refreshOwnDevices(Client *client, const QDomElement &list);
    static bool sameDeviceList(const QDomElement &a, const QDomElement &b, quint32 ignoreLabelOf = 0);
    QString           id() const override;
    QString           name() const override;
    Capabilities      capabilities() const override;
    EncryptedSession *startSession(Capabilities caps, const EncryptionContext &context) override;
    Features          features() const override;
    bool              canDecrypt(const QDomElement &stanza) const override;
    Availability      availability(const Jid &peer) const override;

private:
    EncryptionJob *refreshList(Client *client, const Jid &owner, const QDomElement &list);
    EncryptionJob::Error applyBundles(const Jid &owner, const QMap<quint32, QDomElement> &bundles);
    friend class PqOmemoSession;
    class Private;
    std::unique_ptr<Private> d;
};
}
