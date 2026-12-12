// SPDX-License-Identifier: LGPL-2.1-or-later
#include "../prosody-common/xmppendpoint.h"

#include <iris/xmpp_discoitem.h>
#include <iris/xmpp_message.h>
#include <iris/xmpp_tasks.h>

#include <QtCrypto>
#include <QCoreApplication>
#include <QDomDocument>
#include <QEventLoop>
#include <QTimer>

using namespace XMPP;
using IrisTest::XmppEndpoint;

namespace {

constexpr auto XmlNs = "http://www.w3.org/XML/1998/namespace";
constexpr auto DiscoNs = "http://jabber.org/protocol/disco#info";

// Wait on the real event loop with a finite deadline. No sleeps or synthetic
// stanza injection; each case can use the same authenticated endpoints.
bool waitFor(const std::function<bool()> &done, int timeoutMs = 5000)
{
    if (done())
        return true;
    QEventLoop loop;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (done())
            loop.quit();
    });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    poll.start();
    loop.exec();
    return done();
}

bool check(bool condition, const char *reason)
{
    if (!condition)
        qCritical().noquote() << reason;
    return condition;
}

// Compare the parsed wire infoset independently of the typed Message/Disco
// codecs. Equivalent prefix choices and inherited default namespaces are fine.
QDomDocument parseWire(const QString &xml)
{
    // xmlIncoming is an XML stream fragment, not a standalone document.
    // Stream::xmlToString intentionally omits the inherited jabber:client
    // namespace. Restore only the stream context; explicit namespaces in
    // the fragment (including xmlns="") must still be respected.
    const auto framed = QStringLiteral("<stream xmlns='jabber:client' "
                                       "xmlns:stream='http://etherx.jabber.org/streams'>")
        + xml + QStringLiteral("</stream>");
    QDomDocument doc;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (!doc.setContent(framed, QDomDocument::ParseOption::UseNamespaceProcessing))
#else
    if (!doc.setContent(framed, true))
#endif
        return {};
    return doc;
}

bool messageNamespaces(Client *sender, Client *receiver)
{
    QObject scope;
    const auto id = QStringLiteral("iris-protocol-message-1");
    Message received;
    bool seen = false;
    bool wireNamespaces = false;
    QObject::connect(receiver, &Client::xmlIncoming, &scope, [&](const QString &xml) {
        const auto doc = parseWire(xml);
        const auto root = doc.documentElement().firstChildElement();
        if (root.localName() != QLatin1String("message") || root.attribute(QStringLiteral("id")) != id)
            return;
        auto has = [&](const char *ns, const char *name) {
            return root.elementsByTagNameNS(QLatin1String(ns), QLatin1String(name)).size() == 1;
        };
        const auto bodies = root.elementsByTagNameNS(QStringLiteral("jabber:client"), QStringLiteral("body"));
        bool localized = false;
        for (int i = 0; i < bodies.size(); ++i) {
            const auto body = bodies.at(i).toElement();
            if (body.attributeNS(QLatin1String(XmlNs), QStringLiteral("lang")) == QLatin1String("fr")
                && body.text() == QLatin1String("Bonjour"))
                localized = true;
        }
        const bool origin = has("urn:xmpp:sid:0", "origin-id");
        const bool active = has("http://jabber.org/protocol/chatstates", "active");
        const bool receipt = has("urn:xmpp:receipts", "request");
        const bool hint = has("urn:xmpp:hints", "no-copy");
        const bool valid = root.namespaceURI() == QLatin1String("jabber:client")
            && localized && origin && active && receipt && hint;
        wireNamespaces = wireNamespaces || valid;
        if (!valid) {
            qWarning() << "Message namespace diagnostics: root" << root.namespaceURI()
                       << "localized" << localized << "origin" << origin << "active" << active
                       << "receipt" << receipt << "hint" << hint;
            qWarning().noquote() << xml;
        }
    });
    QObject::connect(receiver, &Client::messageReceived, &scope, [&](const Message &message) {
        if (message.id() == id && message.from() == sender->jid()) {
            received = message;
            seen = true;
        }
    });

    Message message(receiver->jid());
    message.setType(Message::Type::Chat);
    message.setId(id);
    message.setBody(QStringLiteral("Namespace round trip"));
    message.setBody(QStringLiteral("Bonjour"), QStringLiteral("fr"));
    message.setOriginId(QStringLiteral("iris-protocol-origin-1"));
    message.setChatState(StateActive);
    message.setMessageReceipt(ReceiptRequest);
    message.setProcessingHints(Message::NoCopy);
    sender->sendMessage(message);

    return check(waitFor([&]() { return seen; }), "Message not delivered")
        && check(wireNamespaces, "Message extension namespace or xml:lang changed on wire")
        && check(received.body() == QStringLiteral("Namespace round trip"), "Default message body changed")
        && check(received.body(QStringLiteral("fr")) == QStringLiteral("Bonjour"), "Localized body changed")
        && check(received.originId() == message.originId(), "Origin ID changed")
        && check(received.chatState() == StateActive, "Chat state missing")
        && check(received.messageReceipt() == ReceiptRequest, "Receipt request missing")
        && check(received.processingHints().testFlag(Message::NoCopy), "Processing hint missing");
}

bool discoLanguage(Client *requester, Client *responder)
{
    QObject scope;
    const auto identity = DiscoItem::Identity(QStringLiteral("client"), QStringLiteral("pc"),
                                              QStringLiteral("fr"), QStringLiteral("Iris protocol test"));
    responder->setIdentity(identity);
    const auto caps = responder->caps();
    if (!check(caps.isValid() && caps.hashAlgorithm().has_value(), "Responder caps not available"))
        return false;

    const auto node = caps.flatten();
    bool wireLanguage = false;
    QObject::connect(requester, &Client::xmlIncoming, &scope, [&](const QString &xml) {
        const auto doc = parseWire(xml);
        const auto iq = doc.documentElement().firstChildElement();
        const auto query = iq.firstChildElement(QStringLiteral("query"));
        if (iq.localName() != QLatin1String("iq") || iq.attribute(QStringLiteral("type")) != QLatin1String("result")
            || query.namespaceURI() != QLatin1String(DiscoNs) || query.attribute(QStringLiteral("node")) != node)
            return;
        const auto element = query.firstChildElement(QStringLiteral("identity"));
        // QDom's non-namespace-aware lookup can match an attribute by
        // local name, including xml:lang. Inspect its expanded name instead.
        bool unqualifiedLang = false;
        const auto attributes = element.attributes();
        for (int i = 0; i < attributes.size(); ++i) {
            const auto attribute = attributes.item(i).toAttr();
            if (attribute.namespaceURI().isEmpty() && attribute.name() == QLatin1String("lang"))
                unqualifiedLang = true;
        }
        const auto lang = element.attributeNS(QLatin1String(XmlNs), QStringLiteral("lang"));
        if (element.attribute(QStringLiteral("name")) == identity.name
            && lang == identity.lang && !unqualifiedLang) {
            wireLanguage = true;
        } else {
            qWarning() << "Disco identity diagnostics: name" << element.attribute(QStringLiteral("name"))
                       << "xml:lang" << lang << "unqualified lang" << unqualifiedLang;
            qWarning().noquote() << "Unexpected disco identity XML:" << xml;
        }
    });

    bool completed = false;
    bool success = false;
    DiscoItem item;
    auto *task = new JT_DiscoInfo(requester->rootTask());
    task->setAllowCache(false);
    task->get(responder->jid(), node);
    QObject::connect(task, &Task::finished, &scope, [&]() {
        completed = true;
        success = task->success();
        if (success)
            item = task->item();
    });
    task->go(true);

    return check(waitFor([&]() { return completed; }), "Disco request timed out")
        && check(success, "Disco request failed")
        && check(wireLanguage, "Disco response did not use xml:lang")
        && check(item.identities().size() == 1 && item.identities().first() == identity,
                 "Disco identity lost language")
        && check(item.capsHash(*caps.hashAlgorithm()) == caps.version(), "Disco caps hash differs from advertised hash");
}

struct Case {
    const char *name;
    bool (*run)(Client *, Client *);
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    if (argc != 5) {
        qCritical() << "Usage:" << argv[0] << "<alice-full-jid> <password> <bob-full-jid> <password>";
        return 2;
    }

    const Jid aliceJid(QString::fromLocal8Bit(argv[1]));
    const Jid bobJid(QString::fromLocal8Bit(argv[3]));
    if (!aliceJid.isValid() || !bobJid.isValid() || aliceJid.resource().isEmpty() || bobJid.resource().isEmpty()
        || aliceJid.bare() == bobJid.bare()) {
        qCritical() << "Two distinct accounts with full JIDs are required";
        return 2;
    }

    bool aliceReady = false;
    bool bobReady = false;
    bool failed = false;
    XmppEndpoint alice(aliceJid, QString::fromLocal8Bit(argv[2]), false);
    XmppEndpoint bob(bobJid, QString::fromLocal8Bit(argv[4]), false);
    alice.setCapsNode(QStringLiteral("https://iris-ci.local/protocol"));
    bob.setCapsNode(QStringLiteral("https://iris-ci.local/protocol"));
    auto failure = [&](const QString &message) {
        failed = true;
        qCritical().noquote() << message;
    };
    alice.start([&]() { aliceReady = true; }, failure);
    bob.start([&]() { bobReady = true; }, failure);
    if (!waitFor([&]() { return failed || (aliceReady && bobReady); }, 15000) || failed) {
        qCritical() << "Could not connect both Prosody clients";
        return 1;
    }

    // Add small independent wire regressions here. Reuse the server and login
    // fixture; a case must use unique IDs and leave no pending callbacks.
    const Case cases[] = {
        { "message-namespaces", messageNamespaces },
        { "disco-xml-lang", discoLanguage },
    };
    for (const auto &test : cases) {
        qInfo().noquote() << "PROTOCOL_CASE=" << test.name;
        if (!test.run(alice.client(), bob.client()) || failed) {
            qCritical().noquote() << "PROTOCOL_FAIL=" << test.name;
            return 1;
        }
        qInfo().noquote() << "PROTOCOL_PASS=" << test.name;
    }
    qInfo() << "LIVE_PROTOCOL_RESULT=success";
    return 0;
}
