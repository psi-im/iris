// SPDX-License-Identifier: LGPL-2.1-or-later
// Authenticated, bodyless RTT must live inside OMEMO 2 / SCE, not beside it.
#include "../omemo/fixture.h"
#include <iris/xmpp_message.h>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    Endpoint alice(QStringLiteral("alice")), bob(QStringLiteral("bob"));
    if (!alice.omemo->supportedProtocols().testFlag(OmemoProtocol::Omemo2)) {
        qInfo("SKIP: this build has no OMEMO 2 backend");
        return 77;
    }
    for (auto *endpoint : { &alice, &bob })
        check(wait(endpoint->omemo->setUp(), alice, bob)->success(), "OMEMO fixture setup failed");
    check(alice.omemo->readyProtocols().testFlag(OmemoProtocol::Omemo2)
          && bob.omemo->readyProtocols().testFlag(OmemoProtocol::Omemo2), "OMEMO 2 backend required for RTT test");

    const auto exercise = [&](Endpoint &sender, Endpoint &recipient) {
        QDomDocument document;
        const auto ns = QStringLiteral("urn:xmpp:rtt:0");
        auto root = document.createElementNS(ns, QStringLiteral("rtt")); document.appendChild(root);
        root.setAttribute(QStringLiteral("event"), QStringLiteral("new"));
        root.setAttribute(QStringLiteral("seq"), QStringLiteral("7"));
        auto text = document.createElementNS(ns, QStringLiteral("t"));
        text.appendChild(document.createTextNode(QStringLiteral("private RTT \U0001f600"))); root.appendChild(text);
        auto pause = document.createElementNS(ns, QStringLiteral("w"));
        pause.setAttribute(QStringLiteral("n"), QStringLiteral("200")); root.appendChild(pause);
        text = document.createElementNS(ns, QStringLiteral("t"));
        text.appendChild(document.createTextNode(QStringLiteral(" "))); root.appendChild(text);
        Message message(recipient.jid);
        message.setFrom(sender.jid);
        message.setType(Message::Type::Chat);
        message.setRttPayload(document.documentElement());
        message.setProcessingHints(Message::NoStore | Message::NoCopy);
        message.setCarbonsPrivate(true);
        const auto plain = message.toStanza(&sender.stream).element();
        EncryptionContext context;
        context.recipients = { recipient.jid };
        context.options.insert(QStringLiteral("omemoProtocol"), QStringLiteral("omemo2"));
        auto *session = sender.client.encryptionManager()->startSession(OmemoEncryption::methodId(),
                                                                         EncryptionMethod::XmppStanza, context);
        check(session, "RTT encryption session missing");
        auto *job = wait(session->encrypt(plain, context), alice, bob);
        check(job->success(), "Cannot encrypt RTT with OMEMO 2");
        const auto wire = job->stanza();
        check(wire.elementsByTagNameNS(QStringLiteral("urn:xmpp:rtt:0"), QStringLiteral("rtt")).isEmpty(),
              "Plaintext RTT leaked outside encrypted envelope");
        check(wire.elementsByTagNameNS(QStringLiteral("urn:xmpp:omemo:2"), QStringLiteral("encrypted")).size() == 1,
              "OMEMO 2 envelope missing");
        check(wire.elementsByTagNameNS(QStringLiteral("urn:xmpp:hints"), QStringLiteral("no-store")).size() == 1,
              "No-store hint must remain visible to the server");
        bool received = false;
        QObject observer;
        QObject::connect(&recipient.client, &Client::messageReceived, &observer, [&](const Message &m) {
            const auto *metadata = recipient.client.currentEncryptionMetadata();
            check(metadata && metadata->details.value(QStringLiteral("omemoProtocol")).toString() == QLatin1String("omemo2"),
                  "RTT lost authenticated OMEMO 2 delivery metadata");
            check(m.wasEncrypted() && !m.hasBody(), "Bodyless encrypted RTT misclassified");
            const auto rtt = m.rttPayload();
            check(!rtt.isNull() && rtt.attribute(QStringLiteral("seq")) == QLatin1String("7"), "RTT payload lost after SCE restore");
            check(rtt.firstChildElement().text() == QStringLiteral("private RTT \U0001f600"), "RTT Unicode changed");
            check(rtt.lastChildElement().text() == QLatin1String(" "), "Whitespace-only action lost");
            check(rtt.firstChildElement().nextSiblingElement().attribute(QStringLiteral("n")) == QLatin1String("200"),
                  "RTT playback interval lost");
            received = true;
        });
        // A server-side injected RTT element must be discarded by SCE restore.
        QDomDocument hostile;
        auto tampered = hostile.importNode(wire, true).toElement(); hostile.appendChild(tampered);
        tampered.appendChild(hostile.importNode(document.documentElement(), true));
        recipient.stream.inject(tampered);
        for (int i = 0; i < 30 && !received; ++i) pump(alice, bob);
        check(received, "Encrypted RTT did not reach normal Message delivery");

        context.options.insert(QStringLiteral("omemoProtocol"), QStringLiteral("legacy"));
        auto *legacy = wait(session->encrypt(plain, context), alice, bob);
        check(!legacy->success() && legacy->error() == EncryptionJob::Error::Unsupported,
              "Legacy OMEMO must fail closed rather than expose RTT");
        session->close();
    };
    exercise(alice, bob);
    exercise(bob, alice);
    pep.clear();
    qInfo("PASS: bidirectional OMEMO 2 / SCE bodyless RTT, Unicode, waits, whitespace, outer injection and legacy rejection");
}
