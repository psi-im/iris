// SPDX-License-Identifier: LGPL-2.1-or-later
// OMEMO 2 keeps the bundles of all devices of an account in one PEP node. A bundle fetched for one device
// must be that device's item: a server that answers with another item must not get another device's identity
// pinned. Ambiguous cached pins are checked against each device's own bundle before repair. Reuses the OMEMO fixture.
#define main iris_omemoelement_main
#include "omemoelement.cpp"
#undef main
#include <iris/xmpp_pubsub.h>

namespace {
QByteArray pinned(const Endpoint &endpoint, const Jid &owner, uint32_t id)
{
    return endpoint.storage.allData()
        .devices.value(owner.bare())
        .value(id)
        .protocols.value(OmemoProtocol::Omemo2)
        .keyId;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;

    Endpoint alice(QStringLiteral("alice"));
    Endpoint bob(QStringLiteral("bob"));
    Endpoint carol(QStringLiteral("carol"));
    for (auto endpoint : { &alice, &bob, &carol }) {
        auto setUp = wait(endpoint->omemo->setUp(), *endpoint, *endpoint);
        check(setUp->success(), "OMEMO was not set up");
    }
    if (!alice.omemo->supportedProtocols().testFlag(OmemoProtocol::Omemo2)) {
        qInfo("OMEMO bundle item tests skipped: no OMEMO 2");
        pep.clear();
        return 0;
    }
    if (alice.omemo->supportedProtocols().testFlag(OmemoProtocol::Legacy)) {
        for (const auto failedProtocol : { OmemoProtocol::Omemo2, OmemoProtocol::Legacy }) {
            Endpoint device(failedProtocol == OmemoProtocol::Omemo2 ? QStringLiteral("legacy-only-pep")
                                                                    : QStringLiteral("modern-only-pep"));
            const auto failedModern = failedProtocol == OmemoProtocol::Omemo2;
            rejectPepWrite = [failedModern](const QString &node) {
                return failedModern ? node == OmemoEncryption::bundlesNode()
                                    : node.startsWith(OmemoEncryption::legacyNamespaceUri() + QStringLiteral(".bundles:"));
            };
            auto *setup = wait(device.omemo->setUp(), device, alice);
            const auto owner = device.jid.bare();
            const auto id = device.omemo->ownDeviceId();
            const auto legacyBundle = OmemoEncryption::legacyBundleNode(id);
            const auto modern = pep.value(owner).value(OmemoEncryption::bundlesNode()).contains(QString::number(id));
            const auto legacy = pep.value(owner).value(legacyBundle).contains(QStringLiteral("current"));
            check(!setup->success() && device.omemo->isReady(), "Partial setup must preserve local identity");
            check(modern == !failedModern && legacy == failedModern, "One failed bundle blocked the other profile");
            check(pep.value(owner).contains(OmemoEncryption::devicesNode()) == !failedModern
                      && pep.value(owner).contains(OmemoEncryption::legacyDevicesNode()) == failedModern,
                  "A failed bundle was advertised, or the working profile was not announced");
            check(setup->metadata().details.value(QStringLiteral("successfulProfiles")).toStringList().size() == 1
                      && setup->metadata().details.value(QStringLiteral("profileErrors")).toMap().size() == 1,
                  "Partial publication result was lost");
            auto *republish = wait(device.omemo->publishOwnBundle(), device, alice);
            check(!republish->success()
                      && republish->metadata().details.value(QStringLiteral("successfulProfiles")).toStringList().size() == 1,
                  "Bundle replenishment did not attempt both profiles independently");
            rejectPepWrite = {};
            auto *retry = wait(device.omemo->setUp(), device, alice);
            check(retry->success() && device.omemo->ownDeviceId() == id, "Publication retry changed local identity");
        }
    }
    // A restored local identity must preserve the other devices published while it was offline.
    // A valid event in the current connection also supersedes an in-flight IQ result.
    for (const auto protocol : { OmemoProtocol::Omemo2, OmemoProtocol::Legacy }) {
        if (!alice.omemo->supportedProtocols().testFlag(protocol))
            continue;
        const bool legacy = protocol == OmemoProtocol::Legacy;
        Endpoint device(legacy ? QStringLiteral("freshness-legacy") : QStringLiteral("freshness-modern"));
        check(wait(device.omemo->setUp(), device, alice)->success(), "initial setup failed");
        const auto owner = device.jid.bare();
        const auto ownId = device.omemo->ownDeviceId();
        const auto node = legacy ? OmemoEncryption::legacyDevicesNode() : OmemoEncryption::devicesNode();
        const auto ns = legacy ? OmemoEncryption::legacyNamespaceUri() : OmemoEncryption::namespaceUri();
        const uint32_t otherId = ownId == 123456 ? 123457 : 123456;
        const uint32_t newerId = ownId == 123458 ? 123459 : 123458;
        const auto makeList = [&](uint32_t extra) {
            auto root = pepDocument.createElementNS(ns, legacy ? QStringLiteral("list") : QStringLiteral("devices"));
            for (const auto id : { ownId, extra }) {
                auto child = pepDocument.createElementNS(ns, QStringLiteral("device"));
                child.setAttribute(QStringLiteral("id"), QString::number(id));
                root.appendChild(child);
            }
            return root;
        };
        const auto contains = [&](uint32_t id) {
            const auto list = pep.value(owner).value(node).value(QStringLiteral("current"));
            for (auto child = list.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
                if (child.attribute(QStringLiteral("id")).toUInt() == id)
                    return true;
            return false;
        };
        pep[owner][node][QStringLiteral("current")] = makeList(otherId);
        delete device.omemo;
        device.omemo = new OmemoEncryption(&device.client, &device.storage, &device.trust);
        int reads = 0;
        onStanza = [&](const Endpoint &from, QDomElement &stanza) {
            const auto items = stanza.firstChildElement(QStringLiteral("pubsub")).firstChildElement(QStringLiteral("items"));
            if (&from == &device && stanza.attribute(QStringLiteral("type")) == QLatin1String("get")
                && items.attribute(QStringLiteral("node")) == node)
                ++reads;
        };
        check(wait(device.omemo->setUp(), device, alice)->success() && contains(otherId) && reads == 1,
              "setup did not synchronize the restored own device list");
        check(wait(device.omemo->publishOwnDevice(protocol), device, alice)->success() && reads == 1,
              "publication redundantly fetched a synchronized own device list");

        // Simulate a new connection and a newer notification delivered before the older IQ answer.
        emit device.client.disconnected();
        auto *first = device.omemo->refreshDevices(device.jid, protocol, false);
        auto *second = device.omemo->refreshDevices(device.jid, protocol, false);
        emit device.client.pubSubManager()->itemPublished(device.jid, node,
                                                          PubSubItem(QStringLiteral("current"), makeList(newerId)));
        check(wait(first, device, alice)->success() && wait(second, device, alice)->success() && reads == 2,
              "concurrent device-list queries were not coalesced");
        check(wait(device.omemo->publishOwnDevice(protocol), device, alice)->success() && reads == 2
                  && contains(newerId) && !contains(otherId),
              "an older IQ result replaced the current PEP event");
        onStanza = {};
    }

    const auto bobId   = bob.omemo->ownDeviceId();
    const auto bundles = OmemoEncryption::bundlesNode();
    const auto bobJid  = bob.jid.bare();

    // Bob's bundles node holds only the bundle of his other device (carol's keys stand in for it), and the
    // server answers with it whatever item is asked for.
    const auto bobBundle = pep[bobJid][bundles].value(QString::number(bobId));
    check(!bobBundle.isNull(), "bob's OMEMO 2 bundle was not published");
    pep[bobJid][bundles].clear();
    pep[bobJid][bundles][QString::number(carol.omemo->ownDeviceId())]
        = pep[carol.jid.bare()][bundles].value(QString::number(carol.omemo->ownDeviceId()));
    pepIgnoresItemIds = true;
    QDomDocument document;
    const auto   content = fingerprint(document);
    auto wrong = wait(alice.omemo->encryptElement(bob.jid, OmemoProtocol::Omemo2, content, { bobId }), alice, bob);
    check(!wrong->success(), "an element was encrypted with another device's bundle");
    check(pinned(alice, bob.jid, bobId).isEmpty(), "another device's identity was pinned");

    // With his own item the encryption works and bob can read it.
    pep[bobJid][bundles][QString::number(bobId)] = bobBundle;
    auto right = wait(alice.omemo->encryptElement(bob.jid, OmemoProtocol::Omemo2, content, { bobId }), alice, bob);
    check(right->success(), "the element was not encrypted with the device's own bundle");
    auto read = wait(bob.omemo->decryptElement(alice.jid, right->stanza()), alice, bob);
    check(read->success(), "the element encrypted with the right bundle was not decrypted");
    pepIgnoresItemIds = false;

    // An identity pinned for two devices by an earlier build is ambiguous. Restart must preserve the working
    // session until the device's own bundle confirms the pin or proves it wrong.
    Endpoint bobOther(QStringLiteral("bob"));
    auto     otherSetUp = wait(bobOther.omemo->setUp(), bobOther, bobOther);
    check(otherSetUp->success(), "bob's second device was not set up");
    const auto key       = pinned(alice, bob.jid, bobId);
    const auto otherId   = bobOther.omemo->ownDeviceId();
    auto       data      = alice.storage.allData();
    auto       duplicate = data.devices.value(bobJid).value(bobId);
    check(!key.isEmpty() && !duplicate.protocols.value(OmemoProtocol::Omemo2).session.isEmpty(),
          "bob's identity and session were not stored");
    const auto originalSession = duplicate.protocols.value(OmemoProtocol::Omemo2).session;
    const auto otherKey        = bobOther.storage.allData().ownDevice->publicIdentityKey;
    check(otherKey != key, "the fixture needs distinct device identities");
    delete alice.omemo;
    alice.storage.addDevice(bobJid, otherId, duplicate);
    alice.omemo = new OmemoEncryption(&alice.client, &alice.storage, &alice.trust);
    check(alice.omemo->isReady(), "OMEMO did not restart");
    check(
        pinned(alice, bob.jid, bobId) == key && pinned(alice, bob.jid, otherId) == key
            && alice.storage.allData().devices.value(bobJid).value(bobId).protocols.value(OmemoProtocol::Omemo2).session
                == originalSession,
        "restart discarded a working session before checking its device's bundle");
    auto again = wait(alice.omemo->encryptElement(bob.jid, OmemoProtocol::Omemo2, content, { bobId }), alice, bob);
    check(again->success() && pinned(alice, bob.jid, bobId) == key,
          "the device's own bundle did not preserve its correct identity");
    auto readAgain = wait(bob.omemo->decryptElement(alice.jid, again->stanza()), alice, bob);
    check(readAgain->success(), "the element using the preserved session was not decrypted");

    // The other device's own bundle proves the copied pin wrong: replace both the pin and its old session.
    auto repaired = wait(alice.omemo->encryptElement(bob.jid, OmemoProtocol::Omemo2, content, { otherId }), alice, bob);
    check(repaired->success() && pinned(alice, bob.jid, otherId) == otherKey,
          "the ambiguous identity was not repaired from the device's own bundle");
    const auto repairedSession
        = alice.storage.allData().devices.value(bobJid).value(otherId).protocols.value(OmemoProtocol::Omemo2).session;
    check(!repairedSession.isEmpty() && repairedSession != originalSession,
          "the session built for the wrong identity was retained");
    auto readOther = wait(bobOther.omemo->decryptElement(alice.jid, repaired->stanza()), alice, bobOther);
    check(readOther->success(), "the repaired session did not reach the intended device");

    // Sanitizing the own PEP data retires an own device that has no bundle at all, and keeps one whose OMEMO 2
    // bundle a one-item node lost but whose legacy bundle (a node per device) is there.
    if (alice.omemo->supportedProtocols().testFlag(OmemoProtocol::Legacy)) {
        const auto     aliceJid = alice.jid.bare();
        const uint32_t dead = 111111, legacyOnly = 222222;
        const auto     ownId = alice.omemo->ownDeviceId();
        auto           list  = [](const QString &ns, const QString &root, std::initializer_list<uint32_t> ids) {
            auto element = pepDocument.createElementNS(ns, root);
            for (const auto id : ids) {
                auto device = pepDocument.createElementNS(ns, QStringLiteral("device"));
                device.setAttribute(QStringLiteral("id"), QString::number(id));
                element.appendChild(device);
            }
            return element;
        };
        const auto legacyNs = QStringLiteral("eu.siacs.conversations.axolotl");
        pep[aliceJid][OmemoEncryption::devicesNode()][QStringLiteral("current")]
            = list(OmemoEncryption::namespaceUri(), QStringLiteral("devices"), { ownId, dead, legacyOnly });
        pep[aliceJid][OmemoEncryption::legacyDevicesNode()][QStringLiteral("current")]
            = list(legacyNs, QStringLiteral("list"), { ownId, dead, legacyOnly });
        const auto bobLegacy = pep[bobJid][legacyNs + QStringLiteral(".bundles:") + QString::number(bobId)];
        check(!bobLegacy.isEmpty(), "bob's legacy bundle was not published");
        pep[aliceJid][legacyNs + QStringLiteral(".bundles:") + QString::number(legacyOnly)] = bobLegacy;
        auto refresh = wait(alice.omemo->refreshDevices(alice.jid, OmemoProtocol::Legacy, false), alice, bob);
        check(refresh->success(), "the own legacy device list was not read");

        auto sanitize = wait(alice.omemo->sanitizeOwnPep(), alice, bob);
        check(sanitize->success(), "sanitizing the own PEP data failed");
        const auto listed = [&](const QString &node) {
            QList<uint32_t> ids;
            const auto      element = pep[aliceJid][node].value(QStringLiteral("current"));
            for (auto device = element.firstChildElement(QStringLiteral("device")); !device.isNull();
                 device      = device.nextSiblingElement(QStringLiteral("device")))
                ids.append(device.attribute(QStringLiteral("id")).toUInt());
            return ids;
        };
        for (const auto &node : { OmemoEncryption::devicesNode(), OmemoEncryption::legacyDevicesNode() }) {
            const auto ids = listed(node);
            check(ids.contains(ownId) && ids.contains(legacyOnly) && !ids.contains(dead),
                  "sanitizing did not retire exactly the own device without any bundle");
        }
    }

    // A chat message goes with legacy OMEMO when a device of the recipient has no OMEMO 2 bundle but a legacy one,
    // and every device OMEMO 2 would reach is reachable with legacy OMEMO too. Otherwise it stays OMEMO 2.
    if (alice.omemo->supportedProtocols().testFlag(OmemoProtocol::Legacy)) {
        Endpoint dave(QStringLiteral("dave"));
        Endpoint erin(QStringLiteral("erin"));
        for (auto endpoint : { &dave, &erin }) {
            auto setUp = wait(endpoint->omemo->setUp(), dave, erin);
            check(setUp->success(), "OMEMO was not set up");
        }
        const auto     legacyNs = QStringLiteral("eu.siacs.conversations.axolotl");
        const auto     erinJid  = erin.jid.bare();
        const auto     erinId   = erin.omemo->ownDeviceId();
        const uint32_t second   = 333333;
        auto           list     = [](const QString &ns, const QString &root, std::initializer_list<uint32_t> ids) {
            auto element = pepDocument.createElementNS(ns, root);
            for (const auto id : ids) {
                auto device = pepDocument.createElementNS(ns, QStringLiteral("device"));
                device.setAttribute(QStringLiteral("id"), QString::number(id));
                element.appendChild(device);
            }
            return element;
        };
        const auto send = [&](const QString &to) {
            QDomDocument document;
            auto         message = document.createElement(QStringLiteral("message"));
            message.setAttribute(QStringLiteral("to"), to);
            message.setAttribute(QStringLiteral("type"), QStringLiteral("chat"));
            auto body = document.createElement(QStringLiteral("body"));
            body.appendChild(document.createTextNode(QStringLiteral("hello")));
            message.appendChild(body);
            document.appendChild(message);
            EncryptionContext context;
            context.recipients = { Jid(to) };
            std::unique_ptr<EncryptedSession> session(dave.omemo->startSession(EncryptionMethod::XmppStanza, context));
            auto                              job = wait(session->encrypt(message), dave, erin);
            check(job->success(), "the chat message was not encrypted");
            return job->stanza().firstChildElement(QStringLiteral("encrypted")).namespaceURI();
        };
        check(send(erinJid) == OmemoEncryption::namespaceUri(),
              "a message to devices with OMEMO 2 bundles left OMEMO 2");

        pep[erinJid][OmemoEncryption::devicesNode()][QStringLiteral("current")]
            = list(OmemoEncryption::namespaceUri(), QStringLiteral("devices"), { erinId, second });
        pep[erinJid][OmemoEncryption::legacyDevicesNode()][QStringLiteral("current")]
            = list(legacyNs, QStringLiteral("list"), { erinId, second });
        pep[erinJid][legacyNs + QStringLiteral(".bundles:") + QString::number(second)]
            = pep[carol.jid.bare()]
                 [legacyNs + QStringLiteral(".bundles:") + QString::number(carol.omemo->ownDeviceId())];
        auto refresh       = wait(dave.omemo->refreshDevices(erin.jid, OmemoProtocol::Omemo2, false), dave, erin);
        auto refreshLegacy = wait(dave.omemo->refreshDevices(erin.jid, OmemoProtocol::Legacy, false), dave, erin);
        check(refresh->success() && refreshLegacy->success(), "erin's device lists were not read");
        check(send(erinJid) == legacyNs,
              "a message did not fall back to legacy OMEMO for a device without an OMEMO 2 bundle");
    }

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qInfo("OMEMO bundle item tests passed");
    pep.clear();
    return 0;
}
