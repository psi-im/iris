// SPDX-License-Identifier: LGPL-2.1-or-later
#include "fixture.h"
#include <iris/xmpp_forwarding.h>
#include <iris/xmpp_xmlcommon.h>
#include <QCoreApplication>
#include <QtCrypto>

using namespace XMPP;
using namespace MessageTest;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCA::Initializer qca;
    Endpoint         endpoint;
    auto parse = [&](const QString &xml) {
        QDomDocument doc;
        check(XMLHelper::parseDocument(doc, xml, true), "Invalid fixture");
        Message parsed;
        const auto root = doc.documentElement();
        const auto stanza = root.tagName() == "stream" ? root.firstChildElement() : root;
        check(parsed.fromStanza(endpoint.stream.createStanza(stanza)), "Invalid envelope");
        return parsed;
    };

    Message original;
    original.setFrom(Jid("carol@example.test/mobile"));
    original.setId("original");
    original.setBody("quoted text");
    Forwarding quote;
    quote.setType(Forwarding::ForwardedMessage);
    quote.setTimeStamp(QDateTime::fromString("2026-01-01T12:00:00.123Z", Qt::ISODateWithMs));
    quote.setMessage(original);
    Message sent(Jid("alice@example.test"));
    sent.setFrom(Jid("bob@example.test"));
    sent.setType(Message::Type::Chat);
    sent.setForwarded(quote);
    const auto wire = sent.toStanza(&endpoint.stream);
    // The stream supplies jabber:client only to the outer stanza.
    const auto received = parse("<stream xmlns='jabber:client'>" + wire.toString() + "</stream>");
    check(received.forwarded().type() == Forwarding::ForwardedMessage, "Lost direct forward in XML round trip");
    check(received.forwarded().message().body() == original.body() && received.body().isEmpty(),
          "Quote and outer body were conflated");
    check(received.forwarded().timeStamp() == quote.timeStamp(), "Lost forwarded timestamp");
    check(received.displayJid() == sent.from(), "Quote replaced the real sender");
    check(!wire.element().firstChildElement("body").isNull(), "Missing empty outer body");
    check(sent.requiresFullContentEncryption(), "A body-only provider could expose a forwarded message");

    const auto wrapper = QStringLiteral("<forwarded xmlns='urn:xmpp:forward:0'>%1</forwarded>");
    const auto inner = QStringLiteral("<message xmlns='jabber:client' from='carol@example.test' id='quoted'>"
                                      "<body>quoted</body><request xmlns='urn:xmpp:receipts'/>"
                                      "<retract xmlns='urn:xmpp:message-retract:1' id='victim'/>"
                                      "<encrypted xmlns='urn:xmpp:omemo:2'/>"
                                      "<encryption xmlns='urn:xmpp:eme:0' namespace='fake'/></message>");
    const auto outside = QStringLiteral("<message xmlns='jabber:client' from='bob@example.test' id='outer'>"
                                        "<body>comment</body>%1</message>");
    const auto annotated = parse(outside.arg(wrapper.arg(inner)));
    const auto projected = annotated.forwarded().message();
    check(!projected.isNull() && projected.from().bare() == "carol@example.test" && projected.body() == "quoted",
          "Quoted content missing");
    check(annotated.displayMessage().body() == "comment" && annotated.id() == "outer", "Comment or ID lost");
    check(projected.messageReceipt() == ReceiptNone && projected.retraction().isEmpty() && !projected.wasEncrypted()
              && projected.originId().isEmpty() && annotated.messageReceipt() == ReceiptNone,
          "An untrusted inner extension became actionable");

    for (const auto &bad : { wrapper.arg(inner + inner), wrapper.arg(inner) + wrapper.arg(inner),
                             wrapper.arg("<iq xmlns='jabber:client'/>"), wrapper.arg("<presence xmlns='jabber:client'/>"),
                             wrapper.arg("<message><body>wrong namespace</body></message>"),
                             wrapper.arg("<message xmlns='jabber:client'><body><x>nested</x></body></message>"),
                             wrapper.arg("<message xmlns='jabber:client'>" + wrapper.arg(inner) + "</message>") }) {
        const auto msg = parse(outside.arg(bad));
        check(msg.body() == "comment" && msg.forwarded().type() == Forwarding::ForwardedNone,
              "Malformed or ambiguous forward affected the outer message");
    }

    // MAM and Carbons use the protocol wrapper. Its message can itself contain a manual quote.
    QDomDocument doc;
    check(XMLHelper::parseDocument(doc, wrapper.arg(outside.arg(wrapper.arg(inner))), true), "Bad archive fixture");
    Forwarding archived;
    check(archived.fromXml(doc.documentElement(), &endpoint.client), "Archive envelope rejected");
    check(!archived.message().wasEncrypted(), "Quoted EME was applied to the archive envelope");
    archived.setType(Forwarding::ForwardedCarbonsReceived);
    Message carbon;
    carbon.setForwarded(archived);
    check(carbon.displayMessage().body() == "comment"
              && carbon.displayMessage().forwarded().message().body() == "quoted",
          "Transport wrapper and manual quote interfered");
    return 0;
}
